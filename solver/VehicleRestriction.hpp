/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file VehicleRestriction.hpp
 */
#ifndef __VEHICLE_RESTRICTION_HPP__
#define __VEHICLE_RESTRICTION_HPP__
#include "VehicleType.hpp"
#include <iostream>
#include <string>
#include <vector>

//##############################################################################
/**
 * @~japanese 単路部や交差点の通行権を格納する構造体
 * @~english  Struct storing the right-of-way for a section and an intersection
 * @~ @ingroup routing  
 */
struct VehicleRestriction
{
public:
    VehicleRestriction()
    {
        _allowedVehicleTypes.clear();
        _deniedVehicleTypes.clear();
    };
    ~VehicleRestriction() {};

    /**
     * @~japanese 車種 @p type の通行を許可するか
     * @~english  Whether to permit vehicles of type @p type to pass
     */
    bool permitsPassing(const VehicleType type) const;

    /**
     * @~japanese 車種 @p type をAllowリストに追加する
     * @~english  Add vehicle type @p type to allow-list
     */
    void addAllowedVehicleType(const VehicleType& type);

    /**
     * @~japanese 車種 @p type をDenyリストに追加する
     * @~english  Add vehicle type @p type to deny-list
     */
    void addDeniedVehicleType(const VehicleType& type);

    /**
     * @~japanese 直列の単路・転向の両方で通行可能な車種だけを残す
     *
     * @~english  Keep only types permitted by both consecutive sections or turns
     */
    void addPermission(const VehicleRestriction& other);

    /**
     * @~japanese 許可車種の共通部分が空で全車種通行禁止か
     * @~english  Whether an empty intersection of permissions bars all types
     */
    bool deniesAll() const
    {
        return _hasAllowList && _allowedVehicleTypes.empty();
    }

    /**
     * @~japanese Allowリスト，Denyリストを @p out に出力する
     * @~english  Output allow-list and deny-list to @p out
     */
    void print(std::ostream& out) const;

    //==========================================================================
private:
    // 許可リストなし（禁止リストに従う）と空の許可リスト（全禁止）を区別する．
    // Distinguish no allow list (use the deny list) from an empty one (deny all).
    bool _hasAllowList = false;

    /**
     * @~japanese 通行権のAllowリスト (通行許可)
     * @attention Allowリストが優先される
     *
     * @~english  Allow-list of right-of-way (permission to pass)
     * @attention Allow-list takes precedence.
     */
    std::vector<VehicleType> _allowedVehicleTypes;

    /**
     * @~japanese 通行権のDenyリスト (通行禁止)
     * @attention Allowリストが優先される
     *
     * @~english  Deny-list of right-of-way (prohibition to pass)
     * @attention Allow-list takes precedence.
     */
    std::vector<VehicleType> _deniedVehicleTypes;

    //==================================================================
    /**
     * @~japanese @name アクセッサ
     * @~english  @name Accessor
     */
    ///@{
public:
    const std::vector<VehicleType>& allowedVehicleTypes() const
    {
        return _allowedVehicleTypes;
    }

    const std::vector<VehicleType>& deniedVehicleTypes() const
    {
        return _deniedVehicleTypes;
    }

    ///@}
};

#endif //__VEHICLE_RESTRICTION_HPP__
