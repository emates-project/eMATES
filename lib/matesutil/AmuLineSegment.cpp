/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuLineSegment.cpp
 */
#include "AmuLineSegment.hpp"
#include "AmuLinePoly.hpp"
#include "AmuMatrix2D.hpp"
#include "AmuVector.hpp"
#include <cassert>
#include <cmath>

using namespace std;
using namespace amu::geometry;
using namespace amu::math;

//==============================================================================
AmuLineSegment::AmuLineSegment()
    : _pointBegin(), _pointEnd(), _length(0), _mvec(0, 0, 0), _gradient(0)
{
}

//==============================================================================
AmuLineSegment::AmuLineSegment(
    const AmuPoint& beginPoint, const AmuPoint& endPoint)
    : _mvec(0, 0, 0)
{
    setPoints(beginPoint, endPoint);
    setProperty();
}

//==============================================================================
AmuLineSegment::~AmuLineSegment() {}

//==============================================================================
AmuPoint AmuLineSegment::createInteriorPoint(double d0, double d1) const
{
    // 0:0 を指定された場合は AmuPoint のフラグを false にして戻す．
    // If 0:0 is specified, return the AmuPoint with its flag false.
    if (d0 == 0 && d1 == 0)
    {
        cerr << "WARNING: AmuLineSegment:createInteriorPoint : "
             << "Can't calculate interior point of 0:0" << endl;
        return AmuPoint(
            _pointBegin.x(), _pointBegin.y(), _pointBegin.z(), false);
    }
    else
    {
        double x = (d1 * _pointBegin.x() + d0 * _pointEnd.x()) / (d0 + d1);
        double y = (d1 * _pointBegin.y() + d0 * _pointEnd.y()) / (d0 + d1);
        double z = (d1 * _pointBegin.z() + d0 * _pointEnd.z()) / (d0 + d1);
        return AmuPoint(x, y, z);
    }
}

//==============================================================================
bool AmuLineSegment::createIntersectionPoint(
    const AmuLineSegment* cpLine, AmuPoint* result_point) const
{
    AmuLinePoly* polyLine
        = dynamic_cast<AmuLinePoly*>(const_cast<AmuLineSegment*>(cpLine));

    if (polyLine)
    {
        return _createIntersectionPointWithLinePoly(polyLine, result_point);
    }
    else
    {
        return _createIntersectionPointWithLineSegment(cpLine, result_point);
    }
}

//==============================================================================
bool AmuLineSegment::_createIntersectionPointWithLinePoly(
    const AmuLinePoly* cpLinePoly, AmuPoint* result_point) const
{
    const vector<AmuLineSegment>* internalLines = cpLinePoly->internalLines();
    vector<AmuPoint>              candidatePoints;
    candidatePoints.clear();
    for (unsigned int i = 0; i < internalLines->size(); i++)
    {
        AmuPoint tmpPoint;
        if (_createIntersectionPointWithLineSegment(
                &((*internalLines)[i]), &tmpPoint))
        {
            candidatePoints.push_back(tmpPoint);
        }
    }
    if (candidatePoints.empty())
    {
        return false;
    }

    // この線分の始点から最も近い点を戻す
    // Return the closest point from the start of this line segment
    int    minIndex  = 0;
    double minLength = distanceOnLine(candidatePoints[0]);
    for (unsigned int i = 1; i < candidatePoints.size(); i++)
    {
        double tmpLength = distanceOnLine(candidatePoints[i]);
        if (tmpLength < minLength)
        {
            minIndex  = i;
            minLength = tmpLength;
        }
    }
    result_point->setXYZ(
        candidatePoints[minIndex].x(), candidatePoints[minIndex].y(),
        candidatePoints[minIndex].z());
    return true;
}

//==============================================================================
bool AmuLineSegment::_createIntersectionPointWithLineSegment(
    const AmuLineSegment* cpLine, AmuPoint* result_point) const
{
    /*
     * 以下の2つの直線
     *
     *   l1:(x,y,z) = (a0,b0,c0) + t1*(v1x,v1y,v1z)
     *   l2:(x,y,z) = (p0,q0,r0) + t2*(v2x,v2y,v2z)
     *
     * 線分の交点を求めることは，パラメータ t1 または t2 を求めることと同値で
     * ある．ただし，|t1|<=1 かつ |t2|<=1 であり，(a0, b0, c0)，(p0, q0, r0) は
     * それぞれの線分の始点である．上の2式から (x,y,z) を消去すると以下の式が
     * 得られる．
     *
     *   |a0-p0|   |-v1x v2x||t1|
     *   |b0-q0| = |-v1y v2y||t2|
     *   |c0-r0|   |-v1z v2z|
     *
     * 求解の際には逆行列の存在の有無で場合分けをおこなう．
     *
     * -------------------------------------------------------------------------
     * Finding the intersection point of the following 2 lines:
     *
     *   l1:(x,y,z) = (a0,b0,c0) + t1*(v1x,v1y,v1z) , and
     *   l2:(x,y,z) = (p0,q0,r0) + t2*(v2x,v2y,v2z) ,
     *
     * is equivalent to finding the parameter t1 or t2, where |t1|<=1 and
     * |t2|<=1, and (a0, b0, c0) and (p0, q0, r0) are the start points of each 
     * line segment. Eliminating (x, y, z) from the above 2 equations gives the
     * following equation:
     *
     *   |a0-p0|   |-v1x v2x||t1|
     *   |b0-q0| = |-v1y v2y||t2| .
     *   |c0-r0|   |-v1z v2z|
     *
     * When finding the solution, the cases are divided according to the
     * presence or absence of the inverse matrix.
     */
    AmuVector dvec1(_pointBegin, _pointEnd);
    AmuVector dvec2(cpLine->pointBegin(), cpLine->pointEnd());
    AmuVector rvec(cpLine->pointBegin(), _pointBegin);

    for (unsigned int i = 0; i < 3; i++)
    {
        AmuMatrix2D mat(
            -(dvec1[i]), dvec2[i], //
            -(dvec1[(i + 1) % 3]), dvec2[(i + 1) % 3]);
        const double vec[2] = {rvec[i], rvec[(i + 1) % 3]};

        // 逆行列が存在しなければ解はない
        // If there is no inverse matrix, there is no solution
        if (!mat.inverse())
        {
            continue;
        }

        // 交点の候補は線分上に存在するか
        // Whether the intersection candidate exists on the line segment
        double t1 = mat.getItem(0, 0) * vec[0] + mat.getItem(0, 1) * vec[1];
        double t2 = mat.getItem(1, 0) * vec[0] + mat.getItem(1, 1) * vec[1];
        if (t1 < 0 || t1 > 1 || t2 < 0 || t2 > 1)
        {
            continue;
        }

        // 交点のもう1つの座標が一致するか
        // Whether the other coordinate of the intersection matches
        double ic1 //
            = _pointBegin[(i + 2) % 3] + t1 * dvec1[(i + 2) % 3];
        double ic2
            = (cpLine->pointBegin())[(i + 2) % 3] + t2 * dvec2[(i + 2) % 3];
        if (abs(ic1 - ic2) > 1.0e-6)
        {
            continue;
        }

        result_point->setPoint(_pointBegin + t1 * dvec1);
        return true;
    }

    return false;

    /*
     * 上記は (x, y) について処理する以下のコードを拡張したものである． 
     * for ループを使い (y, z)，(z, x) についても処理できるようにした．
     *
     * The above code is an extension of the following code, which focuses on
     * (x, y). It uses a for loop to process (y, z) and (z, x) as well.
     *
     * -------------------------------------------------------------------------
     * AmuMatrix2D mxy(-dvec1.x(), dvec2.x(), -dvec1.y(), dvec2.y());
     * 
     * if (!mxy.inverse()) return false;
     *
     * double t1 = mxy.getItem(0, 0) * rvec.x()
     *     + mxy.getItem(0, 1) * rvec.y();
     * double t2 = mxy.getItem(1, 0) * rvec.x()
     *     + mxy.getItem(1, 1) * recv.y(); 
     * if (t1 < 0 || t1 > 1 || t2 < 0 || t2 > 1) return false;
     *
     * double z1 = beginPoint1.z() + t1 * dvec1.z();
     * double z2 = beginPoint2.z() + t2 * dvec2.z();
     * if (abs(z1 - z2) > 1.0e-6) return false;
     *
     * result_point->setPoint(beginPoint1 + t1 * dvec1);
     * return true;
     */
}

//==============================================================================
bool AmuLineSegment::createIntersectionPointZ0(
    const AmuLineSegment* cpLine, AmuPoint* result_point)
{
    AmuLineSegment line1Z0 = z0();
    AmuLineSegment line2Z0 = cpLine->z0();
    AmuPoint       crossPointZ0;

    if (!line1Z0.createIntersectionPoint(&line2Z0, &crossPointZ0))
    {
        return false;
    }
    *result_point = createInteriorPoint(
        crossPointZ0.distance(line1Z0._pointBegin),
        crossPointZ0.distance(line1Z0._pointEnd));
    return true;
}
