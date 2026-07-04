/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuLinePoly.cpp
 */
#include "AmuLinePoly.hpp"
#include <cassert>
#include <cfloat>

using namespace std;
using namespace amu::geometry;
using namespace amu::math;

//==============================================================================
AmuLinePoly::AmuLinePoly() : AmuLineSegment::AmuLineSegment()
{
    _internalPoints.clear();
    _internalLines.clear();
}

//==============================================================================
AmuLinePoly::AmuLinePoly(const AmuPoint& beginPoint, const AmuPoint& endPoint)
    : AmuLineSegment(beginPoint, endPoint)
{
    _internalPoints.clear();
    _internalLines.clear();
    AmuLinePoly::setProperty();
}

//==============================================================================
AmuLinePoly::~AmuLinePoly() {}

//==============================================================================
void AmuLinePoly::createInternalLines()
{
    AmuPoint tmpPoint = _pointBegin;
    for (unsigned int i = 0; i < _internalPoints.size(); i++)
    {
        _internalLines.push_back(AmuLineSegment(tmpPoint, _internalPoints[i]));
        tmpPoint = _internalPoints[i];
    }
    _internalLines.push_back(AmuLineSegment(tmpPoint, _pointEnd));
    assert(_internalLines.size() == _internalPoints.size() + 1);

    // _lengthを更新する
    // Update _length
    _setLength();
}

//==============================================================================
double AmuLinePoly::_calcDividedLength(
    double length, AmuLineSegment& result_line) const
{
    assert(length >= 0 && length <= _length);
    double resultLength = length;
    result_line         = _internalLines[_internalLines.size() - 1];

    for (unsigned i = 0; i < _internalLines.size(); i++)
    {
        if (resultLength <= _internalLines[i].length())
        {
            result_line = _internalLines[i];
            break;
        }
        resultLength -= _internalLines[i].length();
    }
    return resultLength;
}

//==============================================================================
void AmuLinePoly::_setLength()
{
    _length = 0;
    for (unsigned int i = 0; i < _internalLines.size(); i++)
    {
        _length += _internalLines[i].length();
    }
}

//==============================================================================
AmuPoint AmuLinePoly::position(double length) const
{
    AmuLineSegment line;
    length = _calcDividedLength(length, line);
    return line.position(length);
}

//==============================================================================
AmuVector AmuLinePoly::directionVector(double length) const
{
    AmuLineSegment line;
    _calcDividedLength(length, line);
    return line.directionVector();
}

//==============================================================================
double AmuLinePoly::gradient(double length) const
{
    AmuLineSegment line;
    _calcDividedLength(length, line);
    return line.gradient();
}

//==============================================================================
bool AmuLinePoly::isLeftSide(const AmuPoint& point) const
{
    vector<bool> results;
    results.resize(_internalLines.size());
    for (unsigned i = 0; i < _internalLines.size(); i++)
    {
        results[i] = _internalLines[i].isLeftSide(point);
    }
    for (unsigned i = 1; i < _internalLines.size(); i++)
    {
        /*
         * 内部線分ごとに判定が異なる場合は警告を出すが，最初の線分の結果を使用
         * する
         *
         * Warn if the decision is different for each internal line segment, but
         * use the result of the first line segment.
         */
        if (results[i] != results[0])
        {
            cerr << "AmuLinePoly::isLeftSide() returns multiple values."
                 << endl;
            cerr << "  point: " << point.toString() << endl;
            for (unsigned int j = 0; j < _internalLines.size(); j++)
            {
                const AmuLineSegment& line = _internalLines[i];
                cerr << "  line[" << j << "]: " << line.pointBegin().toString()
                     << "->" << line.pointEnd().toString() << "/ "
                     << (results[j] ? "true" : "false") << endl;
            }
            break;
        }
    }
    return results[0];
}

//==============================================================================
double AmuLinePoly::distance(const AmuPoint& point) const
{
    double resultDistance = DBL_MAX;
    for (unsigned int i = 0; i < _internalLines.size(); i++)
    {
        double d = _internalLines[i].distance(point);
        if (d < resultDistance)
        {
            resultDistance = d;
        }
    }
    return resultDistance;
}

//==============================================================================
double AmuLinePoly::distanceOnLine(const AmuPoint& point) const
{
    double totalLength = 0;
    for (unsigned int i = 0; i < _internalLines.size(); i++)
    {
        AmuVector lineVec  = _internalLines[i].directionVector();
        AmuVector pointVec = AmuVector(_internalLines[i].pointBegin(), point);
        /*
         * 点と線分の関係が以下の式
         *
         *   (p-L_b) = k(L_e - L_s)
         *
         * で表され，かつ 0<=k<=1 であるかどうかで判定する．ここで， p は point,
         * L_s, L_e はそれぞれ _internalLines[i] の始点と終点を表す．
         *
         * Judge by whether the relationship between the point and the line
         * segment can be represented by the following equation:
         *
         *  (p-L_b) = k(L_e - L_s)
         *
         * and at the same time 0<=k<=1. Where p is the point, L_s and L_e are
         * the start and end points of _lineSegment[i], respectively.
         */
        double kx = pointVec.x() / lineVec.x();
        double ky = pointVec.y() / lineVec.y();
        double kz = fabs(lineVec.z()) > 1e-3 ? pointVec.z() / lineVec.z() : kx;
        if (kx >= 0 && kx <= 1 && fabs(kx - ky) < 1e-3 && fabs(kx - kz) < 1e-3)
        {
            totalLength += _internalLines[i].pointBegin().distance(point);
            return totalLength;
        }
        else
        {
            totalLength += _internalLines[i].length();
        }
    }

    /*
     * 以下は point が線分上にないと判定された場合の処理
     *
     * The following is the processing when it is judged that the point is not
     * on the line segment.
     */
    cerr << "AmuLinePoly::_getDistanceOnPolyLine() error." << endl;
    cerr << "  point: " << point.toString() << " is not on polyline." << endl;
    for (unsigned int i = 0; i < _internalLines.size(); i++)
    {
        const AmuLineSegment& line = _internalLines[i];
        cerr << "  line[" << i << "]: " << line.pointBegin().toString() << "->"
             << line.pointEnd().toString() << endl;
    }

    return _length;
}

//==============================================================================
AmuPoint AmuLinePoly::createInteriorPoint(double d0, double d1) const
{
    // 始点からの距離
    // Distance from the start point
    double length = _length * d0 / (d0 + d1);
    // 該当する線分
    // Corresponding line segment
    AmuLineSegment line;

    double dbegin = _calcDividedLength(length, line);
    double dend   = line.length() - dbegin;
    return line.createInteriorPoint(dbegin, dend);
}

//==============================================================================
bool AmuLinePoly::_createIntersectionPointWithLineSegment(
    const AmuLineSegment* cpLine, AmuPoint* result_point) const
{
    /*
     * 上流の内部線分から順に調べ，最初に見つかった交点を格納する．
     *
     * Search in the order from upstream internal line segment, and store the
     * first intersection point found.
     */
    for (unsigned int i = 0; i < _internalLines.size(); i++)
    {
        AmuPoint tmpPoint;
        if (_internalLines[i].createIntersectionPoint(cpLine, result_point))
        {
            return true;
        }
    }
    return false;
}

//==============================================================================
const AmuPoint AmuLinePoly::calcFootOfPerpendicular(const AmuPoint& point) const
{
    /**
     * @todo 仕様は再検討を要する
     */
    /*
     * 内部線分に含まれる垂線の足，内部線分に含まれない垂線の足の集合から，
     * 与えられた point に最も近い点を求める
     *
     * Find the closest point to the given point from the set of legs of
     * perpendiculars that are included and are not included in the internal
     * line segments.
     */
    vector<AmuPoint> inPoints;
    vector<double>   inLength;
    vector<AmuPoint> outPoints;
    vector<double>   outLength;
    _calcAllFootOfPerpendicular(
        point, inPoints, inLength, outPoints, outLength);
    vector<AmuPoint> candidates;
    vector<double>   candidateLength;
    candidates.reserve(inPoints.size() + outPoints.size());
    candidateLength.reserve(inPoints.size() + outPoints.size());

    candidates.insert(candidates.end(), inPoints.begin(), inPoints.end());
    candidates.insert(candidates.end(), outPoints.begin(), outPoints.end());

    candidateLength.insert(
        candidateLength.end(), inLength.begin(), inLength.end());
    candidateLength.insert(
        candidateLength.end(), outLength.begin(), outLength.end());

    double minDistance = candidates[0].distance(point);
    int    minIndex    = 0;
    for (unsigned int i = 1; i < candidates.size(); i++)
    {
        double d = candidates[i].distance(point);
        if (d < minDistance)
        {
            minDistance = d;
            minIndex    = i;
        }
    }

    return candidates[minIndex];
}

//==============================================================================
double AmuLinePoly::calcFootOfPerpendicularLength(const AmuPoint& point) const
{
    /**
     * @todo 仕様は再検討を要する
     */
    /*
     * 内部線分に含まれる垂線の足があればその集合から，それがなければ内部線分に
     * 含まれない垂線の足の集合から，与えられた point ともっとも近い点を探す．
     *
     * Find the closest point to the given point from the set of perpendicular
     * legs included in the internal segments, if any, otherwise from the set
     * of perpendicular legs not included in the internal segments.
     */
    vector<AmuPoint> inPoints;
    vector<double>   inLength;
    vector<AmuPoint> outPoints;
    vector<double>   outLength;
    _calcAllFootOfPerpendicular(
        point, inPoints, inLength, outPoints, outLength);

    // 垂線の足が内側にある線分がある場合
    // If there is a line segment with the perpendicular leg inside
    if (inPoints.size() > 0)
    {
        int    minIndex    = 0;
        double minDistance = inPoints[0].distance(point);
        for (unsigned int i = 1; i < inPoints.size(); i++)
        {
            double d = inPoints[i].distance(point);
            if (d < minDistance)
            {
                minIndex    = i;
                minDistance = d;
            }
        }
        return inLength[minIndex];
    }
    // 垂線の足が内側にある線分がない場合
    // If there is no line segment with the perpendicular leg inside
    else
    {
        int    minIndex    = 0;
        double minDistance = outPoints[0].distance(point);
        for (unsigned int i = 1; i < outPoints.size(); i++)
        {
            double d = outPoints[i].distance(point);
            if (d < minDistance)
            {
                minIndex    = i;
                minDistance = d;
            }
        }
        return outLength[minIndex];
    }
}

//==============================================================================
const AmuPoint AmuLinePoly::calcNearestPoint(const AmuPoint& point) const
{
    /**
     * @todo 仕様は再検討を要する
     */
    /*
     * 始点，終点，内部ポイント，内部線分に含まれる垂線の足の集合から，
     * 与えられた point に最も近い点を探す．
     *
     * Find the closest point to the given point from the set of start point,
     * end point, internal point, and legs of the perpendicular that are
     * included in the interior line segments.
     */
    vector<AmuPoint> inPoints;
    vector<double>   inLength;
    vector<AmuPoint> outPoints;
    vector<double>   outLength;
    _calcAllFootOfPerpendicular(
        point, inPoints, inLength, outPoints, outLength);
    vector<AmuPoint> candidates;
    candidates.reserve(_internalPoints.size() + inPoints.size() + 2);
    candidates.push_back(_pointBegin);
    candidates.insert(
        candidates.end(), _internalPoints.begin(), _internalPoints.end());
    candidates.push_back(_pointEnd);
    candidates.insert(candidates.end(), inPoints.begin(), inPoints.end());

    return _getNearestPoint(point, candidates);
}

//==============================================================================
double AmuLinePoly::calcNearestLength(const AmuPoint& point) const
{
    /**
     * @todo 仕様は再検討を要する
     */
    /*
     * 始点，終点，内部ポイント，内部線分に含まれる垂線の足の集合から，
     * 与えられた point に最も近い点を戻す．
     *
     * Return the closest point to the given point from the set of start point,
     * end point, internal point, and legs of the perpendicular that are
     * included in the interior line segments.
     */
    vector<AmuPoint> inPoints;
    vector<double>   inLength;
    vector<AmuPoint> outPoints;
    vector<double>   outLength;
    _calcAllFootOfPerpendicular(
        point, inPoints, inLength, outPoints, outLength);
    vector<AmuPoint> candidates;
    candidates.reserve(_internalPoints.size() + inPoints.size() + 2);

    candidates.push_back(_pointBegin);
    candidates.insert(
        candidates.end(), _internalPoints.begin(), _internalPoints.end());
    candidates.push_back(_pointEnd);
    candidates.insert(candidates.end(), inPoints.begin(), inPoints.end());

    return distanceOnLine(_getNearestPoint(point, candidates));
}

//==============================================================================
void AmuLinePoly::_calcAllFootOfPerpendicular(
    const AmuPoint& point, vector<AmuPoint>& result_inPoints,
    vector<double>& result_inLength, vector<AmuPoint>& result_outPoints,
    vector<double>& result_outLength) const
{
    double sumLength = 0;
    for (unsigned int i = 0; i < _internalLines.size(); i++)
    {
        double tmpLength
            = _internalLines[i].calcFootOfPerpendicularLength(point);
        AmuPoint tmpPoint = _internalLines[i].calcFootOfPerpendicular(point);
        if (tmpLength >= 0 && tmpLength <= _internalLines[i].length())
        {
            result_inPoints.push_back(tmpPoint);
            result_inLength.push_back(sumLength + tmpLength);
        }
        else
        {
            result_outPoints.push_back(tmpPoint);
            result_outLength.push_back(sumLength + tmpLength);
        }
        sumLength += _internalLines[i].length();
    }
}

//==============================================================================
AmuPoint AmuLinePoly::_getNearestPoint(
    const AmuPoint& from, const vector<AmuPoint>& points) const
{
    assert(points.size() > 0);
    double minDistance = points[0].distance(from);
    int    minIndex    = 0;
    for (unsigned int i = 1; i < points.size(); i++)
    {
        double distance = points[i].distance(from);
        if (distance < minDistance)
        {
            minDistance = distance;
            minIndex    = i;
        }
    }
    return points[minIndex];
}
