/* ******************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file AmuPoint.hpp
 */
#ifndef __AMU_POINT_HPP__
#define __AMU_POINT_HPP__
#include "AmuVector.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <sstream>

/**
 * @defgroup  Geometry
 * @ingroup   Utility
 * @~japanese 幾何
 * @~english  Geometry
 */

// Namespace for AdvMates utilities
namespace amu
{
    /**
     * @~ Namespace for Geometry in AdvMates utilities
     */
    namespace geometry
    {
        /**
         * @~japanese
         * 3次元空間における点を表す
         *
         * @~english
         * Point in 3D space
         *
         * @~ @ingroup Geometry
         */
        class AmuPoint
        {
            friend std::ostream& operator<<(
                std::ostream& out, const AmuPoint& rhs);

        private:
            /**
             * @~japanese @name 座標
             * @~english  @name Coordinates
             */
            ///@{
            double _x;
            double _y;
            double _z;
            ///@}

            /**
             * @~japanese
             * 有効な点であるかどうかのフラグ
             * 
             * @note
             * 初期値はtrue
             *
             * @~english
             * Flag for valid location
             *
             * @note
             * true in default
             */
            bool _isValid;

        public:
            explicit AmuPoint(double x = 0, double y = 0, double z = 0)
            {
                _x       = x;
                _y       = y;
                _z       = z;
                _isValid = true;
            }

            explicit AmuPoint(double x, double y, double z, bool isValid)
            {
                _x       = x;
                _y       = y;
                _z       = z;
                _isValid = isValid;
            }

            /**
             * @~japanese @p anotherPoint の座標をコピーする
             * @~english  Copy coordinates of @p anotherPoint
             */
            void setPoint(const AmuPoint& anotherPoint)
            {
                setXYZ(anotherPoint.x(), anotherPoint.y(), anotherPoint.z());
            }

            /**
             * @~japanese @p anotherPoint との距離を計算する
             * @~english  Compute distance to @p anotherPoint
             */
            double distance(const AmuPoint& anotherPoint) const
            {
                double d = 0;
                d        = (anotherPoint.x() - this->x())
                        * (anotherPoint.x() - this->x())
                    + (anotherPoint.y() - this->y())
                        * (anotherPoint.y() - this->y())
                    + (anotherPoint.z() - this->z())
                        * (anotherPoint.z() - this->z());
                d = sqrt(d);
                return d;
            }

            /**
             * @~japanese
             * z=0平面上に投影した点を生成する
             *
             * @attention
             * 平面上で処理するための一時的な処置であるので多用しない．
             *
             * @~english
             * Generate point projected onto z=0 plane.
             *
             * @attention
             * It is a temporary treatment for calculating on a flat
             * plane, so do not use it frequently. 
             */
            const AmuPoint z0() const
            {
                return AmuPoint(_x, _y, 0, true);
            }

            /**
             * @~japanese 内容を表示する
             * @~english  Print content to stdout
             */
            void print(std::ostream& out) const
            {
                out << toString() << std::endl;
            }

            /**
             * @~japanese 内容を表す文字列を生成する
             * @~english  Generate string representing content
             */
            std::string toString() const
            {
                std::stringstream ss;
                ss << "(" << _x << ", " << _y << ", " << _z << ")";
                return ss.str();
            }

            //==========================================================
            /**
             * @~japanese @name 演算子の定義
             * @~english  @name Definition of operators
             */
            ///@{
            AmuPoint& operator+=(const amu::math::AmuVector& vec);
            AmuPoint& operator-=(const amu::math::AmuVector& vec);

            double operator[](size_t i) const
            {
                switch (i)
                {
                case 0:
                    return _x;
                case 1:
                    return _y;
                case 2:
                    return _z;
                default:
                    exit(EXIT_FAILURE);
                }
            }

            ///@}

            //==========================================================
            /**
             * @~japanese @name アクセッサ
             * @~english  @name Accessor
             */
            ///@{
            void setX(double x)
            {
                _x = x;
            }

            void setY(double y)
            {
                _y = y;
            }

            void setZ(double z)
            {
                _z = z;
            }

            void setXYZ(double x, double y, double z)
            {
                _x = x;
                _y = y;
                _z = z;
            }

            void setValid(bool isValid)
            {
                _isValid = isValid;
            }

            double x() const
            {
                return _x;
            }

            double y() const
            {
                return _y;
            }

            double z() const
            {
                return _z;
            }

            bool isValid() const
            {
                return _isValid;
            }
            ///@}
        };

        //##############################################################
        /**
         * @~japanese @name AmuPointに関する演算の定義
         * @~english  @name Definition of operations related to AmuPoint
         * @~ @relates AmuPoint
         */
        ///@{
        inline bool operator==(const AmuPoint& rhs, const AmuPoint& lhs)
        {
            return (
                std::abs(rhs.x() - lhs.x()) < 10E-6
                && std::abs(rhs.y() - lhs.y()) < 10E-6
                && std::abs(rhs.z() - lhs.z()) < 10E-6);
        }

        inline const AmuPoint operator+(
            const AmuPoint& rhs, const AmuPoint& lhs)
        {
            AmuPoint retval(
                rhs.x() + lhs.x(), rhs.y() + lhs.y(), rhs.z() + lhs.z());
            return retval;
        }

        inline const AmuPoint operator+(
            const AmuPoint& rhs, const amu::math::AmuVector& lhs)
        {
            AmuPoint retval(rhs);
            return retval += lhs;
        }

        inline const AmuPoint operator-(
            const AmuPoint& rhs, const AmuPoint& lhs)
        {
            AmuPoint retval(
                rhs.x() - lhs.x(), rhs.y() - lhs.y(), rhs.z() - lhs.z());
            return retval;
        }

        inline const AmuPoint operator-(
            const AmuPoint& rhs, const amu::math::AmuVector& lhs)
        {
            AmuPoint retval(rhs);
            return retval -= lhs;
        }

        inline const AmuPoint operator*(const AmuPoint& rhs, double factor)
        {
            AmuPoint retval(
                rhs.x() * factor, rhs.y() * factor, rhs.z() * factor);
            return retval;
        }

        inline const AmuPoint operator*(double factor, const AmuPoint& rhs)
        {
            return rhs * factor;
        }

        inline std::ostream& operator<<(std::ostream& out, const AmuPoint& rhs)
        {
            out << "(" << rhs._x << " " << rhs._y << " " << rhs._z << ")";
            return out;
        }

        ///@}

    } // namespace geometry
} // namespace amu

#endif //__AMU_POINT_HPP__
