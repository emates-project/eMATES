/* **************************************************************************
 * Copyright 2014-2024 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file AmuVector.cpp
 */
#include "AmuVector.hpp"
#include "AmuPoint.hpp"
#include <cassert>
#include <cmath>
#include <iostream>

using namespace std;
using namespace amu::geometry;
using namespace amu::math;

//==============================================================================
AmuVector::AmuVector(const AmuPoint& beginPoint, const AmuPoint& endPoint)
{
    _x = endPoint.x() - beginPoint.x();
    _y = endPoint.y() - beginPoint.y();
    _z = endPoint.z() - beginPoint.z();
}

//==============================================================================
void AmuVector::setPoints(const AmuPoint& beginPoint, const AmuPoint& endPoint)
{
    _x = endPoint.x() - beginPoint.x();
    _y = endPoint.y() - beginPoint.y();
    _z = endPoint.z() - beginPoint.z();
}
