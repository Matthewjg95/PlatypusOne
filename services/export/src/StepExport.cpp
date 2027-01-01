#include "platypus/export/StepExport.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <initializer_list>
#include <system_error>
#include <vector>

namespace platypus::exporter {

namespace {

/// Independent of the locale: a decimal comma would corrupt every number.
/// STEP requires the decimal point, which fixed notation always writes here.
std::string real(double value) {
    char buffer[400];
    const auto r =
        std::to_chars(buffer, buffer + sizeof(buffer), value, std::chars_format::fixed, 9);
    return r.ec == std::errc{} ? std::string(buffer, r.ptr) : std::string("0.0");
}

/// Printable ASCII; quotes doubled and backslashes replaced, as both would
/// otherwise end or escape the string.
std::string text(const std::string& s) {
    std::string out = "'";
    for (const char c : s) {
        if (c == '\'')
            out += "''";
        else if (c == '\\')
            out += '/';
        else
            out += c >= ' ' && c <= '~' ? c : '?';
    }
    return out + "'";
}

using Id = std::size_t;

std::string ref(Id id) {
    return "#" + std::to_string(id);
}

std::string list(const std::vector<Id>& ids) {
    std::string out = "(";
    for (std::size_t i = 0; i < ids.size(); ++i)
        out += (i ? "," : "") + ref(ids[i]);
    return out + ")";
}

class Writer {
   public:
    Id add(const std::string& entity) {
        body_ += ref(++last_) + "=" + entity + ";\n";
        return last_;
    }
    Id point(double x, double y, double z) {
        return add("CARTESIAN_POINT('',(" + real(x) + "," + real(y) + "," + real(z) + "))");
    }
    Id direction(double x, double y, double z) {
        return add("DIRECTION('',(" + real(x) + "," + real(y) + "," + real(z) + "))");
    }
    Id axes(Id origin, Id z, Id x) {
        return add("AXIS2_PLACEMENT_3D(''," + ref(origin) + "," + ref(z) + "," + ref(x) + ")");
    }
    Id vertex(double x, double y, double z) {
        return add("VERTEX_POINT(''," + ref(point(x, y, z)) + ")");
    }
    /// Edge from a to b along a line starting at (x, y, z).
    Id straight(Id a, Id b, double x, double y, double z, Id dir) {
        const Id vector = add("VECTOR(''," + ref(dir) + ",1.0)");
        const Id line = add("LINE(''," + ref(point(x, y, z)) + "," + ref(vector) + ")");
        return add("EDGE_CURVE(''," + ref(a) + "," + ref(b) + "," + ref(line) + ",.T.)");
    }
    Id oriented(Id edge, bool forward) {
        return add("ORIENTED_EDGE('',*,*," + ref(edge) + (forward ? ",.T.)" : ",.F.)"));
    }
    Id bound(const std::vector<Id>& orientedEdges, bool outer) {
        const Id loop = add("EDGE_LOOP(''," + list(orientedEdges) + ")");
        return add((outer ? "FACE_OUTER_BOUND(''," : "FACE_BOUND('',") + ref(loop) + ",.T.)");
    }
    Id face(const std::vector<Id>& bounds, Id surface, bool sameSense) {
        return add("ADVANCED_FACE(''," + list(bounds) + "," + ref(surface) +
                   (sameSense ? ",.T.)" : ",.F.)"));
    }
    [[nodiscard]] const std::string& body() const noexcept { return body_; }

   private:
    std::string body_;
    Id last_ = 0;
};

}  // namespace

std::string stepSheet(const SheetProfile& profile, double thickness, const StepInfo& info) {
    if (!(thickness > 0.0) || !std::isfinite(thickness) || !profileProblem(profile).empty())
        return {};

    Writer w;
    const Id up = w.direction(0, 0, 1);
    const Id down = w.direction(0, 0, -1);
    const Id east = w.direction(1, 0, 0);

    std::vector<Id> faces, topBounds, bottomBounds;

    // Every loop is walked with the material on its left (outer
    // counter-clockwise, holes clockwise). A wall is then always: along the
    // bottom, up, back along the top, down, which is counter-clockwise seen
    // from outside the material.
    const auto wall = [&](Id bottom, Id top, bool forward, Id riseAtEnd, Id riseAtStart) {
        return w.bound({w.oriented(bottom, forward), w.oriented(riseAtEnd, true),
                        w.oriented(top, !forward), w.oriented(riseAtStart, false)},
                       true);
    };

    const auto addLoop = [&](const ProfileLoop& loop, bool outer) {
        std::vector<Id> topEdges, bottomEdges;
        if (loop.kind == LoopKind::Circle) {
            const double r = loop.diameter / 2.0, x = loop.centre.x, y = loop.centre.y;
            const auto ring = [&](double z, Id vertex) {
                const Id circle = w.add("CIRCLE(''," + ref(w.axes(w.point(x, y, z), up, east)) +
                                        "," + real(r) + ")");
                return w.add("EDGE_CURVE(''," + ref(vertex) + "," + ref(vertex) + "," +
                             ref(circle) + ",.T.)");
            };
            const Id low = w.vertex(x + r, y, 0), high = w.vertex(x + r, y, thickness);
            const Id bottom = ring(0, low), top = ring(thickness, high);
            const Id seam = w.straight(low, high, x + r, y, 0, up);
            const Id cylinder =
                w.add("CYLINDRICAL_SURFACE(''," + ref(w.axes(w.point(x, y, 0), up, east)) + "," +
                      real(r) + ")");
            // A cylinder's own normal points away from its axis; a hole's
            // wall faces the axis.
            faces.push_back(w.face({wall(bottom, top, outer, seam, seam)}, cylinder, outer));
            topEdges = {w.oriented(top, outer)};
            bottomEdges = {w.oriented(bottom, !outer)};
        } else {
            auto pts = loop.corners;
            auto arcs = loop.arcs;
            const std::size_t n = pts.size();
            arcs.resize(n);  // straight edges unless the loop says otherwise
            if (!outer) {
                // Backwards, the edge after corner i is the one that came
                // before it: corners n-1..0, edges n-2..0, n-1.
                std::reverse(pts.begin(), pts.end());
                std::reverse(arcs.begin(), arcs.end());
                std::rotate(arcs.begin(), arcs.begin() + 1, arcs.end());
                for (auto& arc : arcs)
                    arc.outward = !arc.outward;
            }
            std::vector<Id> low, high, rise;
            for (const auto& p : pts) {
                low.push_back(w.vertex(p.x, p.y, 0));
                high.push_back(w.vertex(p.x, p.y, thickness));
                rise.push_back(w.straight(low.back(), high.back(), p.x, p.y, 0, up));
            }
            for (std::size_t i = 0; i < n; ++i) {
                const std::size_t j = (i + 1) % n;
                if (const auto& arc = arcs[i]; arc.radius > 0.0) {
                    // From here on "outward" means out of the material: the
                    // arc then runs counter-clockwise and its wall faces away
                    // from the axis.
                    const auto edge = [&](double z, Id a, Id b) {
                        const Id circle =
                            w.add("CIRCLE(''," +
                                  ref(w.axes(w.point(arc.centre.x, arc.centre.y, z), up, east)) +
                                  "," + real(arc.radius) + ")");
                        return w.add("EDGE_CURVE(''," + ref(a) + "," + ref(b) + "," + ref(circle) +
                                     (arc.outward ? ",.T.)" : ",.F.)"));
                    };
                    const Id bottom = edge(0, low[i], low[j]);
                    const Id top = edge(thickness, high[i], high[j]);
                    const Id cylinder =
                        w.add("CYLINDRICAL_SURFACE(''," +
                              ref(w.axes(w.point(arc.centre.x, arc.centre.y, 0), up, east)) + "," +
                              real(arc.radius) + ")");
                    faces.push_back(
                        w.face({wall(bottom, top, true, rise[j], rise[i])}, cylinder, arc.outward));
                    topEdges.push_back(w.oriented(top, true));
                    bottomEdges.push_back(w.oriented(bottom, false));
                    continue;
                }
                const double length = std::hypot(pts[j].x - pts[i].x, pts[j].y - pts[i].y);
                const double dx = (pts[j].x - pts[i].x) / length;
                const double dy = (pts[j].y - pts[i].y) / length;
                const Id along = w.direction(dx, dy, 0);
                const Id bottom = w.straight(low[i], low[j], pts[i].x, pts[i].y, 0, along);
                const Id top = w.straight(high[i], high[j], pts[i].x, pts[i].y, thickness, along);
                const Id plane = w.add(
                    "PLANE(''," +
                    ref(w.axes(w.point(pts[i].x, pts[i].y, 0), w.direction(dy, -dx, 0), along)) +
                    ")");
                faces.push_back(w.face({wall(bottom, top, true, rise[j], rise[i])}, plane, true));
                topEdges.push_back(w.oriented(top, true));
                bottomEdges.push_back(w.oriented(bottom, false));
            }
            std::reverse(bottomEdges.begin(), bottomEdges.end());
        }
        topBounds.push_back(w.bound(topEdges, outer));
        bottomBounds.push_back(w.bound(bottomEdges, outer));
    };
    addLoop(profile.outer, true);
    for (const auto& hole : profile.holes)
        addLoop(hole, false);

    const Id topPlane = w.add("PLANE(''," + ref(w.axes(w.point(0, 0, thickness), up, east)) + ")");
    const Id bottomPlane = w.add("PLANE(''," + ref(w.axes(w.point(0, 0, 0), down, east)) + ")");
    faces.push_back(w.face(topBounds, topPlane, true));
    faces.push_back(w.face(bottomBounds, bottomPlane, true));

    const std::string name = text(info.name);
    const Id shell = w.add("CLOSED_SHELL(''," + list(faces) + ")");
    const Id solid = w.add("MANIFOLD_SOLID_BREP(" + name + "," + ref(shell) + ")");

    const Id mm = w.add("(LENGTH_UNIT()NAMED_UNIT(*)SI_UNIT(.MILLI.,.METRE.))");
    const Id rad = w.add("(NAMED_UNIT(*)PLANE_ANGLE_UNIT()SI_UNIT($,.RADIAN.))");
    const Id sr = w.add("(NAMED_UNIT(*)SI_UNIT($,.STERADIAN.)SOLID_ANGLE_UNIT())");
    const Id accuracy = w.add("UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.0E-06)," + ref(mm) +
                              ",'distance_accuracy_value','')");
    const Id context =
        w.add("(GEOMETRIC_REPRESENTATION_CONTEXT(3)GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((" +
              ref(accuracy) + "))GLOBAL_UNIT_ASSIGNED_CONTEXT((" + ref(mm) + "," + ref(rad) + "," +
              ref(sr) + "))REPRESENTATION_CONTEXT('','3D'))");
    const Id frame = w.axes(w.point(0, 0, 0), up, east);
    const Id shape = w.add("ADVANCED_BREP_SHAPE_REPRESENTATION(" + name + ",(" + ref(frame) + "," +
                           ref(solid) + ")," + ref(context) + ")");

    const Id app = w.add("APPLICATION_CONTEXT('automotive design')");
    w.add("APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000," +
          ref(app) + ")");
    const Id productContext = w.add("PRODUCT_CONTEXT(''," + ref(app) + ",'mechanical')");
    const Id product = w.add("PRODUCT(" + name + "," + name + "," + text(info.description) + ",(" +
                             ref(productContext) + "))");
    w.add("PRODUCT_RELATED_PRODUCT_CATEGORY('part',$,(" + ref(product) + "))");
    const Id formation = w.add("PRODUCT_DEFINITION_FORMATION('',''," + ref(product) + ")");
    const Id definitionContext =
        w.add("PRODUCT_DEFINITION_CONTEXT('part definition'," + ref(app) + ",'design')");
    const Id definition = w.add("PRODUCT_DEFINITION('design',''," + ref(formation) + "," +
                                ref(definitionContext) + ")");
    const Id definitionShape = w.add("PRODUCT_DEFINITION_SHAPE('',''," + ref(definition) + ")");
    w.add("SHAPE_DEFINITION_REPRESENTATION(" + ref(definitionShape) + "," + ref(shape) + ")");

    return "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION((" + text(info.description) +
           "),'2;1');\nFILE_NAME(" + text(info.name + ".step") + "," + text(info.timestampUtc) +
           ",(''),(''),'PlatypusOne','PlatypusOne','');\n"
           "FILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));\nENDSEC;\nDATA;\n" +
           w.body() + "ENDSEC;\nEND-ISO-10303-21;\n";
}

}  // namespace platypus::exporter
