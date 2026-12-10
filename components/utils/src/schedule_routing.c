/**
 * @file    schedule_routing.c
 * @author  Aldo Lupio
 * @brief   Source file for schedule routing helpers
 *
 * @copyright Copyright (c) TOLOSAT 2026
 * SPDX-License-Identifier: Apache-2.0
 */

/******************************* Include Files *******************************/

#include "kernel.h"
#include "pus.h"
#include "utils/schedule_routing.h"

/***************************** Macros Definitions ****************************/

/*************************** Functions Declarations **************************/

/*************************** Variables Definitions ***************************/

/*************************** Functions Definitions ***************************/

/**
 * @copydoc GetTcRoutingKey
 */
returnCode_t GetTcRoutingKey(const uint8_t *tc, uint32_t tc_size, pus11RoutingKey_t *key)
{
    returnCode_t return_value = RET_INVALID_PARAM;

    // Check parameters and minimum tc size to extract a key
    if ((tc != NULL) && (key != NULL) && (tc_size >= PUS11_ROUTING_MIN_TC_SIZE))
    {
        // get the APID from the TC
        uint32_t apid = (((uint32_t)tc[0] << 8) | (uint32_t)tc[1]) & PUS11_ROUTING_APID_MASK;

        // Build the key from each id (apid, service, subservice)
        *key         = BUILD_ROUTING_KEY(apid, tc[PUS11_ROUTING_SERVICE_OFFSET], tc[PUS11_ROUTING_SUBSERVICE_OFFSET]);
        return_value = RET_SUCCESSFUL;
    }

    return return_value;
}

/**
 * @copydoc RouteTC
 */
returnCode_t RouteTC(const pus11RoutingTable_t *routing_table, pus11RoutingKey_t key, pus11SchedId_t *sched_id)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check pointer parameters
    if ((routing_table != NULL) && (sched_id != NULL) && ((routing_table->entries != NULL) || (routing_table->size == 0u)))
    {
        // Iterate through the routing table until the first entry is equal
        uint32_t i = 0u;
        while ((i < routing_table->size) && (routing_table->entries[i].key != key))
        {
            i++;
        }

        // Return the schedule id if found (before last table entry)
        if (i < routing_table->size)
        {
            // Assign found id
            *sched_id = routing_table->entries[i].sched_id;
        }
        else
        {
            // Assign default id
            *sched_id = routing_table->default_sched_id;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc CheckRoutingTable
 */
returnCode_t CheckRoutingTable(const pus11RoutingTable_t *routing_table, uint32_t nb_schedules)
{
    returnCode_t return_value = RET_INVALID_PARAM;

    // Check parameters
    if ((routing_table != NULL) && ((routing_table->entries != NULL) || (routing_table->size == 0u)))
    {
        // Check default schedule
        if ((uint32_t)routing_table->default_sched_id < nb_schedules)
        {
            return_value = RET_SUCCESSFUL;

            // Iterate through every schedule entry on the routing table
            for (uint32_t i = 0u; (i < routing_table->size) && (return_value == RET_SUCCESSFUL); i++)
            {
                // Check that the extracted id is contained in the amount of schedules
                if ((uint32_t)routing_table->entries[i].sched_id >= nb_schedules)
                {
                    return_value = RET_INVALID_PARAM;
                }
            }
        }
    }

    return return_value;
}