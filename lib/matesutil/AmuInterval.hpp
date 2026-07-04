/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuInterval.hpp
 */
#ifndef __AMU_INTERVAL_HPP__
#define __AMU_INTERVAL_HPP__
#include <iostream>

/**
 * @defgroup Math
 * @ingroup  Utility
 * @~japanese 数学
 * @~english  Mathematics
 */

// Namespace for AdvMates utilities
namespace amu
{
    /**
     * @~ Namespace for Math in AdvMates utilities
     */
    namespace math
    {
        /**
         * @~japanese 数直線上の区間
         * @~english  Interval on a number line
         * @~ @ingroup Math
         */
        class AmuInterval
        {
            friend std::ostream& operator<<(
                std::ostream& out, const AmuInterval& rhs);

        public:
            AmuInterval() {};

            /**
             * @~japanese 下限，上限を指定して区間を作る
             *
             * @param lower 下限
             * @param upper 上限
             *
             * @~english  Create interval by defining lower and upper bounds
             *
             * @param lower Lower bound
             * @param upper Upper bound
             */
            AmuInterval(double lower, double upper)
            {
                _lower = lower;
                _upper = upper;
            }

            ~AmuInterval() {};

            //==================================================================
            /**
             * @~japanese @p num が区間に含まれるかどうかを判別する
             * @~english  Judge if @p num is in the interval 
             */
            bool includes(double num) const
            {
                return (_lower <= num && num <= _upper);
            }

            //==================================================================
            /**
             * @~japanese 別の区間@p intvl が区間に含まれるかどうかを判別する
             * @~english  Judge if another interval @p intvl is in the interval 
             */
            bool includes(const AmuInterval& intvl) const
            {
                return (_lower <= intvl.lower() && intvl.upper() <= _upper);
            }

            //==================================================================
            /**
             * @~japanese @name 比較演算子
             *
             * 左辺の区間が右辺と重複なく小さければ真を返す
             *
             * @note
             * std::mapのキーとして使うために作成
             *
             * @~english @name Comparison operator
             *
             * Return true if the interval on the left side is less than the
             * interval on the right side without overlap.
             *
             * @note
             * Created for use as keys in std::map
             */
            ///@{
            bool operator<(const AmuInterval& rhs) const
            {
                return (_upper <= rhs.lower());
            }
            bool operator>(const AmuInterval& rhs) const
            {
                return (_lower >= rhs.upper());
            }
            bool operator==(const AmuInterval& rhs) const
            {
                return !(_upper <= rhs.lower() || _lower >= rhs.upper());
            }
            ///@}

            //==================================================================
            /**
             * @~japanese @name アクセッサ
             * @~english  @name Accessor
             */
            ///@{
        public:
            double lower() const
            {
                return _lower;
            }
            double upper() const
            {
                return _upper;
            }
            /// @}

            //==================================================================
        private:
            /**
             * @~japanese 下限
             * @~english  Lower bound
             */
            double _lower;

            /**
             * @~japanese 上限
             * @~english  Upper bound
             */
            double _upper;
        };

        //######################################################################
        /**
         * @~japanese @name AmuIntervalに関する演算の定義
         * @~english  @name Definition of operations related to AmuInterval
         * @~ @relates AmuInterval
         */
        inline std::ostream& operator<<(
            std::ostream& out, const AmuInterval& rhs)
        {
            out << "[" << rhs._lower << " " << rhs._upper << "]";
            return out;
        }

    } // namespace math
} // namespace amu

#endif //__AMU_INTERVAL_HPP__
