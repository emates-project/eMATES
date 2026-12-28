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
            AmuInterval() : _lower(0), _upper(0) {}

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
             * 下端、上端の辞書順。重複判定は比較と分ける。
             *
             * @~english @name Comparison operator
             *
             * Order by lower then upper bound. Overlap is not key equality.
             */
            ///@{
            bool operator<(const AmuInterval& rhs) const
            {
                return _lower < rhs._lower
                    || (_lower == rhs._lower && _upper < rhs._upper);
            }
            bool operator>(const AmuInterval& rhs) const
            {
                return rhs < *this;
            }
            bool operator==(const AmuInterval& rhs) const
            {
                return _lower == rhs._lower && _upper == rhs._upper;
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
