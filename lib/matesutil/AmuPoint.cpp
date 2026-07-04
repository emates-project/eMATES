/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuPoint.cpp
 */
#include "AmuPoint.hpp"
#include "AmuVector.hpp"

using namespace amu::geometry;
using amu::math::AmuVector;

//==============================================================================
AmuPoint& AmuPoint::operator+=(const AmuVector& vec)
{
    _x += vec.x();
    _y += vec.y();
    _z += vec.z();
    return *this;
}

//==============================================================================
AmuPoint& AmuPoint::operator-=(const AmuVector& vec)
{
    _x -= vec.x();
    _y -= vec.y();
    _z -= vec.z();
    return *this;
}
