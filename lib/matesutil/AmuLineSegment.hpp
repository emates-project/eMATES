/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuLineSegment.hpp
 */
#ifndef __AMU_LINE_SEGMENT_H__
#define __AMU_LINE_SEGMENT_H__

#include "AmuPoint.hpp"
#include "AmuVector.hpp"
#include <iostream>
#include <cmath>

// namespace for AdvMates utilities
namespace amu
{
    // namespace for Geometry in AdvMates utilities
    namespace geometry
    {
        class AmuLinePoly;

        //######################################################################
        /**
         * @~japanese 線分
         * 
         * @note
         * 方向ベクトルを持つ．始点と終点を反転させると別の線分になる．
         *
         * @~english  Line segment
         *
         * @note
         * Since it has direction vector, reversing start and end points will
         * result in another line segment.
         *
         * @~ @ingroup Geometry
         */
        class AmuLineSegment
        {
            friend std::ostream& operator<<(
                std::ostream& out, const AmuLineSegment& line);

        protected:
            /**
             * @~japanese 始点
             * @~english  Begin point
             */
            AmuPoint _pointBegin;

            /**
             * @~japanese 終点
             * @~english  End point
             */
            AmuPoint _pointEnd;

            /**
             * @~japanese 長さ
             * @~english  Length
             */
            double _length;

            /**
             * @~japanese 方向ベクトル
             * @attention 正規化していない．
             *
             * @~english  Direction vector
             * @attention Not normalized.
             */
            amu::math::AmuVector _mvec;

            /**
             * @~japanese 勾配 [%]
             * @~english  Gradient [%]
             */
            double _gradient;

        protected:
            //==================================================================
            /**
             * @~japanese 指定された2点から方向ベクトルを作成する
             *
             * @param pt0 始点
             * @param pt1 終点
             *
             * @~english  Generate direction vector by given 2 points.
             *
             * @param pt0 Begin point
             * @param pt1 End point
             */
            void _setVectorFromPoints(const AmuPoint& pt0, const AmuPoint& pt1)
            {
                _mvec.setX(pt1.x() - pt0.x());
                _mvec.setY(pt1.y() - pt0.y());
                _mvec.setZ(pt1.z() - pt0.z());
            }

            //==================================================================
            /**
             * @~japanese 線分の長さを設定する
             * @~english  Set length
             */
            virtual void _setLength()
            {
                _length = sqrt(
                    (_pointEnd.x() - _pointBegin.x())
                        * (_pointEnd.x() - _pointBegin.x())
                    + (_pointEnd.y() - _pointBegin.y())
                        * (_pointEnd.y() - _pointBegin.y())
                    + (_pointEnd.z() - _pointBegin.z())
                        * (_pointEnd.z() - _pointBegin.z()));
            }

            //==================================================================
            /**
             * @~japanese @p cr_mvec を方向ベクトルとして設定する
             * @attention 始点，終点と整合するかチェックしていない．
             *
             * @~english  Set @p cr_mvec as direction vector
             * @attention Not checked consistency with start and end points.
             */
            void _setVector(const amu::math::AmuVector& cr_mvec)
            {
                _mvec.setX(cr_mvec.x());
                _mvec.setY(cr_mvec.y());
                _mvec.setZ(cr_mvec.z());
            }

            //==================================================================
            /**
             * @~japanese 勾配をセットする
             * @~english  Set gradient
             */
            void _setGradient()
            {
                _gradient = ((_pointEnd.z() - _pointBegin.z()) * 100)
                    / sqrt((_pointEnd.x() - _pointBegin.x())
                               * (_pointEnd.x() - _pointBegin.x())
                           + (_pointEnd.y() - _pointBegin.y())
                               * (_pointEnd.y() - _pointBegin.y()));
            }

        public:
            //==================================================================
            AmuLineSegment();
            AmuLineSegment(
                const AmuPoint& beginPoint, const AmuPoint& endPoint);
            virtual ~AmuLineSegment();

            //==================================================================
            /**
             * @~japanese 既にある線分に始点，終点を設定する
             * @~english  Set start and end points for existing line
             */
            void setPoints(const AmuPoint& beginPoint, const AmuPoint& endPoint)
            {
                _pointBegin = beginPoint;
                _pointEnd   = endPoint;
            }

            //==================================================================
            /**
             * @~japanese 線分の属性を設定する
             * @~english  Set line property
             */
            void setProperty()
            {
                _setLength();
                _setVectorFromPoints(_pointBegin, _pointEnd);
                _setGradient();
            }

            //==================================================================
            /**
             * @~japanese 始点から距離 @p length にある点を生成する
             * @~english  Generate point at distance @p length from start point
             */
            virtual AmuPoint position(double length) const
            {
                amu::math::AmuVector dvec = directionVector();
                dvec.normalize();
                return _pointBegin + dvec * length;
            }

            //==================================================================
            /**
             * @~japanese
             * 始点から距離 @p length にある点の方向ベクトルを求める
             *
             * @~english
             * Obtain direction vector of the point at distance @p length from
             * start point
             */
            virtual amu::math::AmuVector directionVector(double) const
            {
                return _mvec;
            }

            //==================================================================
            /**
             * @~japanese
             * 始点から距離 @p length にある点の勾配を求める
             *
             * @~english
             * Obtain gradient of the point at distance @p length from start
             * point
             */
            virtual double gradient(double) const
            {
                return _gradient;
            }

            //==================================================================
            /**
             * @~japanese 逆向きの線分を生成する
             * @attention 用途によっては継承が必要
             *
             * @~english  Generate reversed line segment
             * @attention Inheritance is necessary depending on the usage
             */
            const AmuLineSegment reversal() const
            {
                return AmuLineSegment(_pointEnd, _pointBegin);
            }

            //==================================================================
            /**
             * @~japanese 点@p point が線分の左側にあるかを調べる
             * @~english  Check if @p point is to the left of the line
             */
            virtual bool isLeftSide(const AmuPoint& point) const
            {
                /*
                 * 正弦の正負で判定する．
                 * Judge by positive/negative of sin.
                 */
                amu::math::AmuVector v(_pointBegin, point);
                double               s = (_mvec.x() * v.y() - _mvec.y() * v.x())
                    / (_mvec.size() * v.size());
                return (s > 0);
            }

            //==================================================================
            /**
             * @~japanese
             * 他の線分 @p cpLine と始点終点が一致するかどうかを返す
             * 
             * @note
             * 始点と終点が逆でも構わない
             * 
             * @~english
             * Returns whether the start and end points match another line 
             * segment @p cpLine
             * 
             * @note
             * It doesn't matter if the starting point and ending point are
             * reversed.
             */
            virtual bool coincidesWith(const AmuLineSegment& line) const
            {
                return (
                    (_pointBegin == line._pointBegin
                     && _pointEnd == line._pointEnd)
                    || (_pointBegin == line._pointEnd
                        && _pointEnd == line._pointBegin));
            }

            //==================================================================
            /**
             * @~japanese 点@p point との距離を求める
             * @~english  Compute distance to @p point.
             * @~ @see calcNearestPoint()
             */
            virtual double distance(const AmuPoint& point) const
            {
                return point.distance(calcNearestPoint(point));
            }

            //==================================================================
            /**
             * @~japanese
             * 始点から@p pointまでの線分に沿った点の距離を求める
             *
             * @~english
             * Compute distance along line from start point to @p point
             */
            virtual double distanceOnLine(const AmuPoint& point) const
            {
                return _pointBegin.distance(point);
            }

            //==================================================================
            /**
             * @~japanese
             * 線分を( @p d0 : @p d1 )に内分した点を生成する
             *
             * @~english
             * Generate point by internally dividing line into
             * ( @p d0 : @p d1 )
             */
            virtual AmuPoint createInteriorPoint(double d0, double d1) const;

            //==================================================================
            /**
             * @~japanese
             * 他の線分 (派生クラスを含む) との交点を生成する
             *
             * @param cpLine 交わる線
             * @param[in,out] result_point 交点
             * @return 交点が存在するか
             *
             * @~english
             * Generate intersection point with other line (including derived
             * classes).
             *
             * @param cpLine intersecting lines
             * @param[in,out] intersection point
             * @return whether an intersection exists
             */
            virtual bool createIntersectionPoint(
                const AmuLineSegment* cpLine, AmuPoint* result_point) const;

        protected:
            //==================================================================
            /**
             * @~japanese @name 特定の対象向けのcreateIntersectionPoint
             * @~english  @name createIntersectionPoint for specific targets
             * @~ @see createIntersectionPoint
             */
            ///@{
            virtual bool _createIntersectionPointWithLineSegment(
                const AmuLineSegment* cpLine, AmuPoint* result_point) const;

            virtual bool _createIntersectionPointWithLinePoly(
                const AmuLinePoly* cpLine, AmuPoint* result_point) const;
            ///@}

        public:
            //==================================================================
            /**
             * @~japanese @p point から下ろした垂線の足を生成する
             * @note 想定される用途にあわせ，線分の外の点であっても返す
             *
             * @~english  Generate perpendicular foot down from @p point
             * @note Generate even point outside the line, for intended use
             */
            virtual const AmuPoint calcFootOfPerpendicular(
                const AmuPoint& point) const
            {
                const double l = calcFootOfPerpendicularLength(point);
                return createInteriorPoint(l, length() - l);
            }

            //==================================================================
            /**
             * @~japanese
             * @p point から下ろした垂線の足の，始点からの距離を求める
             *
             * @note
             * 戻り値が負値であれば始点の外側，_lengthより大きければ終点の外側に
             * ある．
             *
             * @~english
             * Compute distance from begin point to perpendicular foot drawn
             * from @p point
             *
             * If the return value is negative, it is outside the start point,
             * and if it is greater than _length, it is outside the end point.
             */
            virtual double calcFootOfPerpendicularLength(
                const AmuPoint& point) const
            {
                amu::math::AmuVector v(_pointBegin, point);
                // ab=|a||b|cosT -> ab/|b|=|a|cosT(=l)
                double l = _mvec.calcScalar(v) / _mvec.size();
                return l;
            }

            //==================================================================
            /**
             * @~japanese @p point からもっとも近い点を生成する
             *
             * @note
             * 垂線の足が線分上にあれば垂線の足，そうでなければ始点あるいは
             * 終点を返す
             *
             * @~english  Generate nearest point from @p point
             *
             * @note
             * If perpendicular foot is on the line, return it. Otherwise return
             * the begin or end point.
             */
            virtual const AmuPoint calcNearestPoint(const AmuPoint& point) const
            {
                const double lmax = length();
                double       l    = calcFootOfPerpendicularLength(point);
                if (l < 0)
                {
                    return pointBegin();
                }
                else if (l > lmax)
                {
                    return pointEnd();
                }
                else
                {
                    return createInteriorPoint(l, lmax - l);
                }
            }

            //==================================================================
            /**
             * @~japanese
             * @p point からもっとも近い線分上の点までの距離を求める
             *
             * @~english
             * Compute distance from @p point to the nearest point on the line.
             */
            virtual double calcNearestLength(const AmuPoint& point) const
            {
                const double lmax = length();
                double       l    = calcFootOfPerpendicularLength(point);
                if (l < 0)
                    return 0;
                else if (l > lmax)
                    return lmax;
                else
                    return l;
            }

            //==================================================================
            /** 
             * @~japanese z=0平面上に投影した線分を生成する
             *
             * @attention
             * 平面上で処理するための一時的な処置であるので多用しない．
             *
             * @~english  Generate line projected onto z=0 plane.
             * 
             * @attention
             * It is a temporary treatment for calculating on a flat plane, so
             * do not use it frequently. 
             *
             */
            virtual const AmuLineSegment z0() const
            {
                return AmuLineSegment(_pointBegin.z0(), _pointEnd.z0());
            }

            //==================================================================
            /**
             * @~japanese
             * z=0平面に投影した線分の交差をチェックし交点を生成する
             *
             * 平面に投影した線分同士で交差判定を行う．交点が存在する場合，
             * 自分の直線上に射影した交点を@p crossPointに代入する．
             *
             * @param cpLine 交わる線
             * @param[in,out] result_point 交点
             * @return 交点が存在するか
             *
             * @attention
             * 平面上で処理するための一時的な処置であるので多用しない．
             *
             * @~english
             * Check the intersection of lines projected onto z=0 plane and
             * generate intersection point
             *
             * Performed intersection detection between lines projected onto
             * z=0 plane. If intersection point exists, generate point projected
             * onto line and assign to @p crossPoint.
             *
             * @param cpLine intersecting lines
             * @param[in,out] intersection point
             * @return whether an intersection exists
             *
             * @attention
             * It is a temporary treatment for calculating on a flat plane, so
             * do not use it frequently. 
             */
            bool createIntersectionPointZ0(
                const AmuLineSegment* cpLine, AmuPoint* result_point);

            //==========================================================
            /**
             * @~japanese @name アクセッサ
             * @~english  @name Accessor
             */
            ///@{
            const AmuPoint& pointBegin() const
            {
                return _pointBegin;
            }
            const AmuPoint& pointEnd() const
            {
                return _pointEnd;
            }
            double length() const
            {
                return _length;
            }
            const amu::math::AmuVector& directionVector() const
            {
                return _mvec;
            }
            double gradient() const
            {
                return _gradient;
            }
            ///@}
        };

        //##############################################################
        /**
         * @~japanese
         * @name AmuLineSegmentに関する演算の定義
         *
         * @~english
         * @name Definition of operations related to AmuLineSegment
         *
         * @~ @relates AmuLineSegment
         */
        ///@{
        inline std::ostream& operator<<(
            std::ostream& out, const AmuLineSegment& line)
        {
            out << line._pointBegin << "-" << line._pointEnd;
            return out;
        }
        ///@}

    } // namespace geometry
} // namespace amu

#endif // __AMU_LINE_SEGMENT_H__
