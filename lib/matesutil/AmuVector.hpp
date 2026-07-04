/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuVector.hpp
 */
#ifndef __AMU_VECTOR_HPP__
#define __AMU_VECTOR_HPP__

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <sstream>

// Namespace for AdvMates utilities
namespace amu
{
    // Forward declaration
    namespace geometry
    {
        class AmuPoint;
    }

    // Namespace for Math in AdvMates utilities
    namespace math
    {
        //######################################################################
        /**
         * @~japanese 3次元空間ベクトル
         * @~english  3D-space vector
         * @~ @ingroup Math
         */
        class AmuVector
        {
            friend std::ostream& operator<<(
                std::ostream& out, const AmuVector& rhs);
        private:
            /**
             * @~japanese @name 成分
             * @~english  @name Components
             */
            ///@{
            double _x;
            double _y;
            double _z;
            /// @}

            //==================================================================
        public:
            AmuVector() {};

            /**
             * @~japanese
             * 始点・終点を指定してベクトルを生成する
             *
             * @~english
             * Generate vector with setting begin and end points.
             */
            AmuVector(
                const amu::geometry::AmuPoint& beginPoint,
                const amu::geometry::AmuPoint& endPoint);

            /**
             * @~japanese 成分を指定してベクトルを生成する
             * @~english  Generate vector with setting components.
             */
            AmuVector(double x, double y, double z)
            {
                _x = x;
                _y = y;
                _z = z;
            }

            AmuVector(const AmuVector& crV)
            {
                _x = crV.x();
                _y = crV.y();
                _z = crV.z();
            }

            ~AmuVector() {}

            //==================================================================
            /**
             * @~japanese ベクトルの長さを計算する
             * @~english  Compute size of vector
             */
            double size() const
            {
                return sqrt(_x * _x + _y * _y + _z * _z);
            }

            //==================================================================
            /**
             * @~japanese 長さ1に正規化する
             * @~english  Normalize to size 1
             */
            void normalize()
            {
                double s = size();
                _x       = _x / s;
                _y       = _y / s;
                _z       = _z / s;
            }

            //==================================================================
            /**
             * @~japanese
             * xy平面に平行に角度 @p theta [rad]だけ回転させる
             *
             * @~english
             * Rotate by angle @p theta [rad] parallel to xy-plane
             */
            void revoltXY(double theta)
            {
                // cos -sin
                // sin  cos
                double       tmp_x, tmp_y;
                const double c = cos(theta), s = sin(theta);
                tmp_x = _x * c - _y * s;
                tmp_y = _x * s + _y * c;
                this->setX(tmp_x);
                this->setY(tmp_y);
            }

            //==================================================================
            /**
             * @~japanese ベクトル @p crV との内積を計算する
             * @~english  Compute dot product with the vector @p crV
             */
            double calcScalar(const AmuVector& crV) const
            {
                return _x * crV._x + _y * crV._y + _z * crV._z;
            }

            //==================================================================
            /**
             * @~japanese @p crV となす角 (-pi[rad]からpi[rad]) を求める
             *
             * 相手のベクトルから見た自分の回転角を返す
             *
             * @~english  Find angle (-pi[rad] to pi[rad]) with @p crV
             *
             * Compute rotation angle as seen from the opponent's vector
             */
            double calcAngle(const AmuVector& crV) const
            {
                /*
                 * 外積，内積からそれぞれsin，cosを算出し，atan2を用いて
                 * 角度を求める
                 *
                 * Calculate sin and cos from cross and dot product,
                 * respectively, and use atan2 to find angle
                 */
                double x0 = _x;
                double y0 = _y;
                double z0 = _z;
                double x1 = crV.x();
                double y1 = crV.y();
                double z1 = crV.z();

                double    c = calcScalar(crV);
                AmuVector cross(
                    y1 * z0 - y0 * z1, z1 * x0 - z0 * x1, x1 * y0 - x0 * y1);
                double s     = cross.size();
                double theta = atan2(s, c);

                /**
                 * 外積の方向が視線方向(0,0,1)と反対であれば符号を反転
                 * Invert sign if the direction of the cross product
                 * is opposite to the viewing direction (0,0,1)
                 */
                double dir = cross.calcScalar(AmuVector(0, 0, 1));
                if (dir < 0)
                    theta *= -1;
                return theta;
            }

            //==================================================================
            /**
             * @~japanese @p crV を軸に反転する
             * @attention xy平面に限定される
             *
             * @~english  Flip around @p crV
             * @attention Limited to xy-plane
             */
            void invert(const AmuVector& crV)
            {
                double angle = calcAngle(crV);
                // XY平面に限定される
                // Limited to XY plane
                revoltXY(angle * 2);
            }

            //==================================================================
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
            AmuVector& operator+=(const AmuVector& rhs)
            {
                _x += rhs._x;
                _y += rhs._y;
                _z += rhs._z;
                return *this;
            }

            AmuVector& operator-=(const AmuVector& rhs)
            {
                _x -= rhs._x;
                _y -= rhs._y;
                _z -= rhs._z;
                return *this;
            }

            AmuVector& operator*=(double k)
            {
                _x *= k;
                _y *= k;
                _z *= k;
                return *this;
            }

            AmuVector& operator/=(double d)
            {
                _x /= d;
                _y /= d;
                _z /= d;
                return *this;
            }

            AmuVector& operator=(const AmuVector& rhs)
            {
                _x = rhs._x;
                _y = rhs._y;
                _z = rhs._z;
                return *this;
            }

            const AmuVector operator-() const
            {
                return AmuVector(-_x, -_y, -_z);
            }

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

            void setPoints(
                const amu::geometry::AmuPoint& beginPoint,
                const amu::geometry::AmuPoint& endPoint);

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

            ///@}
        };

        //######################################################################
        /**
         * @~japanese @name AmuVectorに関する演算の定義
         * @~english  @name Definition of operations related to AmuVector
         * @~ @relates AmuVector
         */
        ///@{
        inline AmuVector operator+(const AmuVector& lhs, const AmuVector& rhs)
        {
            return (AmuVector(lhs) += rhs);
        }

        inline AmuVector operator-(const AmuVector& lhs, const AmuVector& rhs)
        {
            return (AmuVector(lhs) -= rhs);
        }

        inline AmuVector operator*(const AmuVector& lhs, double k)
        {
            return (AmuVector(lhs) *= k);
        }

        inline AmuVector operator*(double k, const AmuVector& rhs)
        {
            return (AmuVector(rhs) *= k);
        }

        inline AmuVector operator/(const AmuVector& lhs, double k)
        {
            return (AmuVector(lhs) /= k);
        }

        inline std::ostream& operator<<(std::ostream& out, const AmuVector& rhs)
        {
            out << "(" << rhs._x << " " << rhs._y << " " << rhs._z << ")";
            return out;
        }

        ///@}

    } // namespace math
} // namespace amu

#endif //__AMU_VECTOR_HPP__
