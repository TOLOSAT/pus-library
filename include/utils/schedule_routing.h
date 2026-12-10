/**
 * @file    schedule_routing.h
 * @author  Aldo Lupio
 * @brief   Header file for schedule routing helpers
 *
 * @copyright Copyright (c) TOLOSAT 2026
 * SPDX-License-Identifier: Apache-2.0
 */

/**
 * @defgroup middlewares Middlewares
 * @{
 * @defgroup pus PUS Library
 * @{
 * @defgroup schedule_routing Schedule Routing
 * @brief PUS specific schedule priority routing.
 * @{
 */

#ifndef SCHEDULE_ROUTING_H
#define SCHEDULE_ROUTING_H

/******************************* Include Files *******************************/

#include "pus_types.h"
#include "tables_management.h"

/***************************** Macros Definitions ****************************/

/** Minimum size of a TC required to extract its routing key (SPP header + PUS flags + service + subservice) */
#define PUS11_ROUTING_MIN_TC_SIZE       (SPP_HEADER_SIZE + 3u)

#define PUS11_ROUTING_APID_MASK         0x07FFu                /**< APID mask on the bytes of the SPP header */
#define PUS11_ROUTING_SERVICE_OFFSET    (SPP_HEADER_SIZE + 1u) /**< Offset of the PUS service type in a raw TC */
#define PUS11_ROUTING_SUBSERVICE_OFFSET (SPP_HEADER_SIZE + 2u) /**< Offset of the PUS subservice type in a raw TC */

/***************************** Types Definitions *****************************/

/**
 * @struct  pus11RoutingKey_t
 * @brief PUS11 routing key type (APID + PUS service + PUS subservice)
 */
typedef uint32_t pus11RoutingKey_t;

/**
 * @struct  pus11SchedId_t
 * @brief PUS11 schedule priority id (0 is the highest priority)
 */
typedef uint8_t pus11SchedId_t;

/**
 * @struct  pus11RoutingEntry_t
 * @brief   Entry of the PUS11 routing table (routing key, subschedule id)
 */
typedef struct
{
    pus11RoutingKey_t key;   /**< @brief Routing key (APID + service + subservice) */
    pus11SchedId_t sched_id; /**< @brief Schedule receiving the TC matching the key */
} pus11RoutingEntry_t;

/**
 * @struct  pus11RoutingTable_t
 * @brief   PUS11 routing table
 */
typedef struct
{
    uint32_t size;                      /**< @brief Number of entries in the routing table */
    const pus11RoutingEntry_t *entries; /**< @brief Routing entries */
    pus11SchedId_t default_sched_id;    /**< @brief Default routing schedule */
} pus11RoutingTable_t;

/*************************** Functions Declarations **************************/

/**
 * @fn          GetTcRoutingKey(const uint8_t *tc, uint32_t tc_size, pus11RoutingKey_t *key)
 * @brief       Builds the routing key (apid + service + subservice) from a raw TC
 * @param[in]   tc       Raw TC
 * @param[in]   tc_size  Size of the TC
 * @param[out]  key      Routing key (apid + service + subservice)
 * @retval      #RET_INVALID_PARAM if a pointer is NULL
 * @retval      #RET_INVALID_PARAM if the TC is too small
 * @retval      #RET_SUCCESSFUL else
 */
extern returnCode_t GetTcRoutingKey(const uint8_t *tc, uint32_t tc_size, pus11RoutingKey_t *key);

/**
 * @fn          RouteTC(const pus11RoutingTable_t *routing_table, pus11RoutingKey_t key, pus11SchedId_t *sched_id)
 * @brief       Finds the priority schedule given a routing key. If the key is not found, it is routed to the default
 * @param[in]   routing_table Routing table with known (key, schedule) id pairs
 * @param[in]   key           Routing key of the TC
 * @param[out]  sched_id      Schedule receiving the TC
 * @retval      #RET_INVALID_PARAM if a pointer is NULL
 * @retval      #RET_SUCCESSFUL else (key found or default used)
 */
extern returnCode_t RouteTC(const pus11RoutingTable_t *routing_table, pus11RoutingKey_t key, pus11SchedId_t *sched_id);

/**
 * @fn          CheckRoutingTable(const pus11RoutingTable_t *routing_table, uint32_t nb_schedules)
 * @brief       Checks that every schedule id of the routing table exists in the PUS11 environment
 * @param[in]   routing_table Routing table
 * @param[in]   nb_schedules  Number of schedules in the PUS11 environment
 * @retval      #RET_INVALID_PARAM if the table is NULL or erroneous
 * @retval      #RET_SUCCESSFUL else
 */
extern returnCode_t CheckRoutingTable(const pus11RoutingTable_t *routing_table, uint32_t nb_schedules);

#endif /* SCHEDULE_ROUTING_H */

/**
 * @}
 * @}
 * @}
 */