/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuMatrix.hpp
 */
#ifndef __AMU_MATRIX_HPP__
#define __AMU_MATRIX_HPP__

// namespace for AdvMates utilities
namespace amu
{
    // namespace for Math in AdvMates utilities
    namespace math
    {
        /**
         * @~japanese 行列を表す抽象基底クラス
         * @~english  Abstract base class representing Matrix
         * @~ @ingroup Math
         */
        class AmuMatrix
        {
        public:
            AmuMatrix() {}
            virtual ~AmuMatrix() {}

            /**
             * @~japanese 行列式を計算する
             * @~english  Compute determinant
             */
            virtual double delta() const = 0;

            /**
             * @~japanese
             * 逆行列に変換する
             *
             * @return 逆行列の作成に成功したかどうか
             *
             * @~english
             * Convert to inverse matrix
             * 
             * @return
             * Whether inverse matrix was successfully created.
             */
            virtual bool inverse() = 0;

            /**
             * @~japanese
             * ( @p i, @p j ) 成分を返す
             *
             * @~english
             * Return ( @p i , @p j )-component
             */
            virtual double getItem(int i, int j) const = 0;
        };

    } // namespace math
} // namespace amu
#endif
