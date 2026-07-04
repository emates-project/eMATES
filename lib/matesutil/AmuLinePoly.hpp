/* ******************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file AmuLinePoly.hpp
 */
#ifndef __AMU_LINE_POLY_HPP__
#define __AMU_LINE_POLY_HPP__

#include "AmuLineSegment.hpp"
#include "AmuPoint.hpp"
#include "AmuVector.hpp"
#include <vector>

// namespace for AdvMates utilities
namespace amu
{
    // namespace for Geometry in AdvMates utilities
    namespace geometry
    {
        //######################################################################
        /**
         * @~japanese 多直線近似曲線
         * @~english  Polyliner curve
         * @~ @ingroup Geometry
         */
        class AmuLinePoly : public AmuLineSegment
        {
        protected:
            /**
             * @~japanese 内部ポイント
             * @~english  Internal points
             */
            std::vector<AmuPoint> _internalPoints;

            /**
             * @~japanese 内部線分
             * @~english  Internal line segments
             */
            std::vector<AmuLineSegment> _internalLines;

        public:
            AmuLinePoly();
            AmuLinePoly(const AmuPoint& beginPoint, const AmuPoint& endPoint);
            virtual ~AmuLinePoly();

            //==================================================================
            /**
             * @~japanese 内部ポイントを追加する
             * @~english  Add internal point
             */
            void addPoint(AmuPoint point)
            {
                _internalPoints.push_back(point);
            }

            //==================================================================
            /**
             * @~japanese 与えられた内部ポイントから内部線分を生成する
             * @~english  Generate internal lines from given internal points
             */
            void createInternalLines();

        protected:
            //==================================================================
            /**
             * @~japanese
             * 指定した点が含まれる線分を探し，その線分上のlengthを返す
             *
             * @~english
             * Find line segment containing the specified point and return the
             * length on found line segment
             */
            double _calcDividedLength(
                double length, AmuLineSegment& result_line) const;

            //==================================================================
            /**
             * @~japanese
             * @p point から内部線分すべてへの垂線の足を求める
             *
             * @~english
             * Obtain perpendicular foots on all internal lines, down from
             * @p point
             */
            void _calcAllFootOfPerpendicular(
                const AmuPoint& point, std::vector<AmuPoint>& result_inPoints,
                std::vector<double>&   result_inLength,
                std::vector<AmuPoint>& result_outPoints,
                std::vector<double>&   result_outLength) const;

            //==================================================================
            /**
             * @~japanese
             * @p points のうち@p from からの直線距離が最短の点を求める
             *
             * @~english
             * Decide the point with shortest linear distance @p from among
             * @p points.
             */
            AmuPoint _getNearestPoint(
                const AmuPoint&              from,
                const std::vector<AmuPoint>& points) const;

            //==========================================================
            /**
             * @~japanese @name 親クラスの関数のオーバーライド
             * @~english  @name Override functions of parent class
             */
            ///@{
        protected:
            virtual void _setLength() override;

        public:
            virtual AmuPoint position(double length) const override;

            virtual amu::math::AmuVector directionVector(
                double length) const override;

            virtual double gradient(double length) const override;

            virtual bool isLeftSide(const AmuPoint& point) const override;

            virtual double distance(const AmuPoint& point) const override;

            virtual double distanceOnLine(const AmuPoint& point) const override;

            virtual AmuPoint createInteriorPoint(
                double d0, double d1) const override;

        protected:
            bool _createIntersectionPointWithLineSegment(
                const AmuLineSegment* cpLine,
                AmuPoint*             result_point) const override;

        public:
            virtual const AmuPoint calcFootOfPerpendicular(
                const AmuPoint& point) const override;

            virtual double calcFootOfPerpendicularLength(
                const AmuPoint& point) const override;

            virtual const AmuPoint calcNearestPoint(
                const AmuPoint& point) const override;

            virtual double calcNearestLength(
                const AmuPoint& point) const override;

            //==========================================================
            /**
             * @~japanese @name アクセッサ
             * @~english  @name Accessor
             */
            ///@{
        public:
            const std::vector<AmuPoint>* internalPoints() const
            {
                return &_internalPoints;
            }
            const std::vector<AmuLineSegment>* internalLines() const
            {
                return &_internalLines;
            }
            /// @}
        };

    } // namespace geometry
} // namespace amu

#endif //__AMU_LINE_POLY_HPP__
