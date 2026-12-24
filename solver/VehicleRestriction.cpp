/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file VehicleRestriction.cpp
 */
#include "VehicleRestriction.hpp"
#include "CustomMessage.hpp"
#include <algorithm>
#include <sstream>

using namespace std;

//==============================================================================
namespace
{
    void addUnique(vector<VehicleType>& types, const VehicleType& type)
    {
        if (find(types.begin(), types.end(), type) == types.end())
        {
            types.emplace_back(type);
        }
    }
}

//==============================================================================
void VehicleRestriction::addAllowedVehicleType(const VehicleType& type)
{
    _hasAllowList = true;
    addUnique(_allowedVehicleTypes, type);
}

//==============================================================================
void VehicleRestriction::addDeniedVehicleType(const VehicleType& type)
{
    addUnique(_deniedVehicleTypes, type);
}

//==============================================================================
bool VehicleRestriction::permitsPassing(const VehicleType type) const
{
    // 同一規則内では許可リストが優先される．
    // Within one rule the allow list takes precedence.
    if (_hasAllowList)
    {
        return find(_allowedVehicleTypes.begin(), _allowedVehicleTypes.end(), type)
            != _allowedVehicleTypes.end();
    }
    return find(_deniedVehicleTypes.begin(), _deniedVehicleTypes.end(), type)
        == _deniedVehicleTypes.end();
}

//==============================================================================
void VehicleRestriction::addPermission(const VehicleRestriction& other)
{
    if (deniesAll() || (!other._hasAllowList && other._deniedVehicleTypes.empty()))
    {
        return;
    }

    // 禁止リストだけなら禁止車種の和集合をとる．
    // With only deny lists, take the union of prohibited types.
    if (!_hasAllowList && !other._hasAllowList)
    {
        for (const auto& type : other._deniedVehicleTypes)
        {
            addDeniedVehicleType(type);
        }
        return;
    }

    // 一方の許可リストから，他方の規則でも通れる車種だけを残す．
    // Filter one allow list by the other rule, even if the result is empty.
    const auto& candidates
        = _hasAllowList ? _allowedVehicleTypes : other._allowedVehicleTypes;
    const auto& filter = _hasAllowList ? other : *this;
    vector<VehicleType> allowed;
    for (const auto& type : candidates)
    {
        if (filter.permitsPassing(type))
        {
            allowed.emplace_back(type);
        }
    }
    _allowedVehicleTypes.swap(allowed);
    _deniedVehicleTypes.clear();
    _hasAllowList = true;
}

//==============================================================================
void VehicleRestriction::print(ostream& out) const
{
    ostringstream oss;
    if (deniesAll())
    {
        oss << "DenyList: ALL";
    }
    else if (!_allowedVehicleTypes.empty())
    {
        oss << "AllowList: ";
        for (auto itr : _allowedVehicleTypes)
        {
            oss << itr << " ";
        }
    }
    if (!_deniedVehicleTypes.empty())
    {
        oss << "DenyList: ";
        for (auto itr : _deniedVehicleTypes)
        {
            oss << itr << " ";
        }
    }
    amu::msg::message(out, oss.str());
}
