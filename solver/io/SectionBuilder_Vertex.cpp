/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file SectionBuilder_Vertex.cpp
 */
#include "SectionBuilder.hpp"
#include "../Intersection.hpp"
#include <AmuLinePoly.hpp>
#include <AmuLineSegment.hpp>
#include <AmuPoint.hpp>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>

using namespace std;
using namespace amu::geometry;

//======================================================================
bool SectionBuilder::_generateVertexes()
{
    double x = 0.0, y = 0.0, z = 0.0;
    for (int i = 0; i < 2; i++)
    {
        // 接続する交差点の境界の属性を用いる
        // Use border property of incident intersection
        Intersection*  nextInter = _section->intersection(i);
        AmuLineSegment edge      = nextInter->edgeToNextInter(
            _section->anotherIntersection(nextInter));

        _section->addVertex(edge.pointBegin());
        x += edge.pointBegin().x();
        y += edge.pointBegin().y();
        z += edge.pointBegin().z();

        _section->addVertex(edge.pointEnd());
        x += edge.pointEnd().x();
        y += edge.pointEnd().y();
        z += edge.pointEnd().z();
    }
    _section->setCenter(AmuPoint(
        x / _section->numVertexes(), y / _section->numVertexes(),
        z / _section->numVertexes()));
    _section->calcLength();

    return true;
}

//======================================================================
bool SectionBuilder::_validateGeometry() const
{
    // 座標の大きさによる丸めを考慮する。最小道路長は設けない。
    // Allow for coordinate roundoff without imposing a minimum road length.
    const auto& a = _section->vertex(0);
    const auto& b = _section->vertex(1);
    const auto& c = _section->vertex(2);
    const auto& d = _section->vertex(3);
    double scale = 1.0;
    for (const auto* p : {&a, &b, &c, &d})
        scale = max({scale, abs(p->x()), abs(p->y())});
    const double roundoff = 64 * numeric_limits<double>::epsilon() * scale;
    const double tol = 1e-8 + roundoff;

    // 符号付き垂直距離で内部交差と端点付近の接触を区別する。
    // Signed distances in metres distinguish proper crossings from contact.
    const auto side = [tol](const AmuPoint& p, const AmuPoint& q,
                            const AmuPoint& r) {
        const double x = q.x() - p.x(), y = q.y() - p.y();
        const double cross = x * (r.y() - p.y()) - y * (r.x() - p.x());
        return abs(cross) <= tol * hypot(x, y) ? 0 : (cross < 0 ? -1 : 1);
    };
    const int ab = side(a, b, c) * side(a, b, d);
    const int cd = side(c, d, a) * side(c, d, b);
    const bool crossed = ab < 0 && cd < 0;
    // 同一境界への退化は単なる端点接触と区別する。
    // Distinguish coincident borders at machine precision from a near touch.
    const auto same = [roundoff](const AmuPoint& p, const AmuPoint& q) {
        return hypot(p.x() - q.x(), p.y() - q.y()) <= roundoff;
    };
    const bool collapsed = (same(a, d) && same(b, c))
                           || (same(a, c) && same(b, d));
    const bool badBorders = crossed || collapsed;
    const auto overlap = [tol](double p, double q, double r, double s) {
        return max(min(p, q), min(r, s)) <= min(max(p, q), max(r, s)) + tol;
    };
    const bool contact = ab <= 0 && cd <= 0
        && overlap(a.x(), b.x(), c.x(), d.x())
        && overlap(a.y(), b.y(), c.y(), d.y());
    if (badBorders || contact)
    {
        ostringstream message;
        message << setprecision(15) << (badBorders ? "ERROR: " : "WARNING: ")
                << "section[" << _section->id() << "] "
                << (crossed ? "crossing" : collapsed ? "coincident" : "possibly touching")
                << " end borders " << a << "-" << b << " and " << c << "-" << d
                << ". Check node positions, widths and intersection vertices.";
        cerr << message.str() << endl;
    }

    bool valid = !badBorders;
    for (const auto& entry : _section->lanes())
    {
        const auto* lane = entry.second;
        const auto* line = lane->lineSegment();
        const int from = _section->isUp(lane) ? 0 : 1;
        const auto* start = _section->intersection(from);
        const auto* end = _section->intersection(1 - from);
        const auto& p = line->pointBegin();
        const auto& q = line->pointEnd();
        const bool simple = _section->numIn(from) == _section->numOut(1 - from)
                            && !dynamic_cast<const AmuLinePoly*>(line);
        // 分岐と曲線は入口の接線を境界の法線と比較し、警告に留める。
        // At splits and curves compare the local tangent to the entry
        // normal. A global chord is not a reliable rejection criterion.
        double x = end->center().x() - start->center().x();
        double y = end->center().y() - start->center().y();
        if (!simple)
        {
            const auto& left = _section->vertex(2 * from);
            const auto& right = _section->vertex(2 * from + 1);
            const double nx = right.y() - left.y(), ny = left.x() - right.x();
            const int sign = nx * x + ny * y < 0 ? -1 : 1;
            x = sign * nx;
            y = sign * ny;
        }
        const double norm = hypot(x, y);
        const auto tangent = line->directionVector(0);
        const double projection = norm > tol
            ? (x * tangent.x() + y * tangent.y()) / norm : 0;
        const bool invalid = !isfinite(lane->length()) || lane->length() <= 0
                             || !isfinite(projection) || (simple && projection < -tol);
        if (!badBorders && !invalid && projection > tol)
            continue;
        valid = valid && !invalid;
        ostringstream message;
        message << setprecision(15)
                << (invalid ? "ERROR: " : badBorders ? "INFO: " : "WARNING: ")
                << "section[" << _section->id() << "] lane[" << lane->id()
                << "] " << start->id() << "->" << end->id()
                << " begin=" << p << " end=" << q << " length_m=" << lane->length()
                << (simple ? " projection_m=" : " local_projection_m=") << projection;
        if (simple && projection < -tol)
            message << " reversed lane";
        if (invalid || projection <= tol)
            message << " (check lane direction and intersection vertices)";
        cerr << message.str() << endl;
    }
    return valid;
}
