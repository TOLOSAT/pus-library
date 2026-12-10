/**
 * @file    pus11.c
 * @author  Merlin Kooshmanian
 * @brief   Source file for PUS 11 functions (Time-based scheduling)
 *
 * @copyright Copyright (c) TOLOSAT 2026
 * SPDX-License-Identifier: Apache-2.0
 */

/******************************* Include Files *******************************/

#include <string.h>

#include "kernel.h"
#include "tm_management.h"
#include "services/pus11.h"
#include "utils/schedule_management.h"
#include "utils/schedule_routing.h"

/***************************** Macros Definitions ****************************/

#define ZERO_FILLED_DATA_SIZE 512u /**< Size of zero filled data (used for reset purposes) */

/*************************** Functions Declarations **************************/

static returnCode_t SetScheduleStatus(pus11Env_t *pus11_env, pus11Status_t new_status);
static returnCode_t InitSchedule(pus11Schedule_t *schedule);
static returnCode_t TryPopNextTC(pus11Schedule_t *schedule, pusTC_t *delayed_tc, time_t *next_tc_release_date);
static returnCode_t AddSingleTC(pus11Env_t *pus11_env, uint8_t *tc_data, uint32_t offset, uint32_t data_size, pusExecutionError_t *error_code);
static returnCode_t AllocateDataSlot(pus11Schedule_t *schedule, pus11DataIndex_t *data_index);
static returnCode_t ResetScheduleAndData(pus11Schedule_t *schedule);
static returnCode_t ReadTableInfo(pus11Schedule_t *schedule, pus11DataTableInfo_t *pus11_table_info);
static returnCode_t WriteTableInfo(pus11Schedule_t *schedule, pus11DataTableInfo_t *pus11_table_info);
static returnCode_t ReadDataFromTable(pus11Schedule_t *schedule, pus11Data_t *pus11_data, pus11DataIndex_t data_index);
static returnCode_t WriteDataToTable(pus11Schedule_t *schedule, pus11Data_t *pus11_data, pus11DataIndex_t data_index);

/*************************** Variables Definitions ***************************/

/*************************** Functions Definitions ***************************/

/**
 * @copydoc InitS11
 */
returnCode_t InitS11(pus11Env_t *pus11_env)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((pus11_env != NULL) && (pus11_env->schedules != NULL))
    {
        // Check that the routing table only targets existing subschedules
        return_value = CheckRoutingTable(pus11_env->routing_table, pus11_env->nb_schedules);

        // Initialize all the priority schedules
        for (uint32_t i = 0u; (i < pus11_env->nb_schedules) && (return_value == RET_SUCCESSFUL); i++)
        {
            return_value = InitSchedule(&pus11_env->schedules[i]);
        }

        // Initialize the tc buffer device if successful
        if (return_value == RET_SUCCESSFUL)
        {
            return_value = DeviceOpen(&pus11_env->dev_delayed_tc, DEVICE_TYPE_BUFFER, pus11_env->buffer_delayed_tc);
        }

        // Check the tc buffer device status
        if (return_value == RET_SUCCESSFUL)
        {
            pus11_env->status = PUS_INITIALIZED;
        }
        else
        {
            pus11_env->status = PUS_ERROR;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc TryReleaseDelayedTC
 */
returnCode_t TryReleaseDelayedTC(pus11Env_t *pus11_env, time_t *next_tc_release_date)
{
    returnCode_t return_value = RET_SUCCESSFUL;
    pusTC_t delayed_tc        = { 0 };

    // Check parameter(s)
    if ((pus11_env != NULL) && (next_tc_release_date != NULL) && (pus11_env->status == PUS_INITIALIZED))
    {
        // Check if pus11 is enabled
        if (pus11_env->pus11_status == PUS11_ENABLE)
        {
            uint32_t nb_dates = 0u;
            return_value      = RET_NOT_AVAILABLE;

            // Search subschedules by priority if any
            for (uint32_t i = 0u; (i < pus11_env->nb_schedules) && (return_value == RET_NOT_AVAILABLE); i++)
            {
                time_t sched_next_date = 0u;
                return_value           = TryPopNextTC(&pus11_env->schedules[i], &delayed_tc, &sched_next_date);

                // Update the earliest release date among the subschedules
                if (((return_value == RET_SUCCESSFUL) || (return_value == RET_NOT_AVAILABLE))
                    && ((nb_dates == 0u) || (sched_next_date < *next_tc_release_date)))
                {
                    *next_tc_release_date = sched_next_date;
                    nb_dates++;
                }
            }

            if (return_value == RET_SUCCESSFUL)
            {
                // Delayed TC available, send it to TC receiver
                return_value = DeviceWrite(pus11_env->dev_delayed_tc, (data_t)&delayed_tc, TC_MAX_SIZE);
                if (return_value == RET_SUCCESSFUL)
                {
                    taskNo_t tc_receiver = NO_TASK;
                    return_value         = DeviceIoctl(pus11_env->dev_delayed_tc, IOCTL_BUFFER_GET_RECEIVER, &tc_receiver, sizeof(taskNo_t));
                    if ((return_value == RET_SUCCESSFUL) && (tc_receiver != NO_TASK))
                    {
                        return_value = SendSignal(tc_receiver, SIGNAL_NEW_TC);
                    }
                }
            }
        }
        else
        {
            return_value = RET_INVALID_PARAM;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc ExecuteS11SS1
 */
returnCode_t ExecuteS11SS1(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Unused Parameters
    (void)(tc);
    (void)(tm);

    // Check parameter(s)
    if ((env != NULL) && (error_code != NULL))
    {
        // Error code Initialization
        *error_code = PUS_EXECUTION_NO_ERROR;

        // Set schedule status to enabled
        return_value = SetScheduleStatus((pus11Env_t *)env, PUS11_ENABLE);
        if (return_value != RET_SUCCESSFUL)
        {
            *error_code = PUS_EXECUTION_UNAVAILABLE;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc ExecuteS11SS2
 */
returnCode_t ExecuteS11SS2(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Unused Parameters
    (void)(tc);
    (void)(tm);

    // Check parameter(s)
    if ((env != NULL) && (error_code != NULL))
    {
        // Error code Initialization
        *error_code = PUS_EXECUTION_NO_ERROR;

        // Set schedule status to disabled
        return_value = SetScheduleStatus((pus11Env_t *)env, PUS11_DISABLE);
        if (return_value != RET_SUCCESSFUL)
        {
            *error_code = PUS_EXECUTION_UNAVAILABLE;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc ExecuteS11SS3
 */
returnCode_t ExecuteS11SS3(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Unused Parameters
    (void)(tc);
    (void)(tm);

    // Check parameter(s)
    if ((env != NULL) && (error_code != NULL))
    {
        // Error code Initialization
        *error_code = PUS_EXECUTION_NO_ERROR;

        // Get environment
        pus11Env_t *pus11_env = (pus11Env_t *)env;

        // Check if pus11 is initialized
        if (pus11_env->status == PUS_INITIALIZED)
        {
            // iterate through all subschedules
            returnCode_t failed_reset = RET_SUCCESSFUL;
            for (uint32_t i = 0u; i < pus11_env->nb_schedules; i++)
            {
                // try to reset each subschedule independently of the result
                returnCode_t ret = ResetScheduleAndData(&pus11_env->schedules[i]);
                if ((ret != RET_SUCCESSFUL) && (failed_reset == RET_SUCCESSFUL))
                {
                    // store if an error occurred
                    failed_reset = ret;
                }
            }
            // error reported since one or more subschedules could not be reset
            if (failed_reset != RET_SUCCESSFUL)
            {
                return_value = RET_NOT_AVAILABLE;
                *error_code  = PUS_EXECUTION_FAILED;
            }
        }
        else
        {
            return_value = RET_INVALID_PARAM;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc ExecuteS11SS4
 */
returnCode_t ExecuteS11SS4(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Unused Parameters
    (void)(tm);

    // Check parameter(s)
    if ((env != NULL) && (tc != NULL) && (error_code != NULL))
    {
        // Error code Initialization
        *error_code = PUS_EXECUTION_NO_ERROR;

        // Get environment
        pus11Env_t *pus11_env = (pus11Env_t *)env;

        // Check if PUS11 is initialized and enabled
        if ((pus11_env->status == PUS_INITIALIZED) && (pus11_env->pus11_status == PUS11_ENABLE))
        {
            // Get the N number of data
            pusNField_t N   = ((pusNField_t)(tc->data[0]) << 8) | ((pusNField_t)(tc->data[1]));
            uint32_t offset = sizeof(pusNField_t);

            // Get data from TC
            pusNField_t i = 0u;
            while ((return_value == RET_SUCCESSFUL) && (i < N))
            {
                // Check the offset is not out of the bound and CUC and SPPHEAD can be read
                if ((offset + SPP_HEADER_SIZE + sizeof(cucTime_t)) < TC_MAX_DATA_SIZE)
                {
                    // First get data i size
                    uint32_t data_i_tc_size =
                        SPP_HEADER_SIZE
                        + (((uint32_t)(tc->data[offset + sizeof(cucTime_t) + 4u]) << 8) | ((uint32_t)(tc->data[offset + sizeof(cucTime_t) + 5u])))
                        + 1u; // TO DO : get a proper getter for TC size
                    uint32_t data_i_size = sizeof(cucTime_t) + data_i_tc_size;

                    // Check the buffer won't be read or written out of the bound
                    if ((data_i_size <= PUS11_ACTIVITY_DATA_MAX_SIZE) && ((offset + data_i_size) <= TC_MAX_DATA_SIZE))
                    {
                        // Add TC into schedule and data table
                        return_value = AddSingleTC(pus11_env, tc->data, offset, data_i_size, error_code);

                        // Update index and offset
                        offset += data_i_size;
                        i++;
                    }
                    else
                    {
                        return_value = RET_INVALID_PARAM;
                        *error_code  = PUS_EXECUTION_UNEXPECTED_DATA;
                    }
                }
                else
                {
                    return_value = RET_INVALID_PARAM;
                    *error_code  = PUS_EXECUTION_UNEXPECTED_DATA;
                }
            }
        }
        else
        {
            return_value = RET_NOT_AVAILABLE;
            *error_code  = PUS_EXECUTION_UNAVAILABLE;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn          SetScheduleStatus(pus11Env_t *pus11_env, pus11Status_t new_status)
 * @brief       Function that sets the PUS11 schedule status
 * @param[in,out]   pus11_env PUS11 environment
 * @param[in]       new_status New status to apply (PUS11_ENABLE or PUS11_DISABLE)
 * @retval          #RET_INVALID_PARAM if pus11_env is NULL
 * @retval          #RET_INVALID_PARAM if PUS11 is not initialized
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t SetScheduleStatus(pus11Env_t *pus11_env, pus11Status_t new_status)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if (pus11_env != NULL)
    {
        // Check if pus11 is initialized
        if (pus11_env->status == PUS_INITIALIZED)
        {
            // Set PUS11 status
            pus11_env->pus11_status = new_status;
        }
        else
        {
            return_value = RET_INVALID_PARAM;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn              InitSchedule(pus11Schedule_t *schedule)
 * @brief           Opens the devices of one subschedule and resets its files if they are incomplete
 * @param[in,out]   schedule Subschedule to initialise
 * @retval          #RET_INVALID_PARAM if schedule is NULL
 * @retval          #RET_ERROR (or device error code) if a device cannot be opened or reset
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t InitSchedule(pus11Schedule_t *schedule)
{
    returnCode_t return_value = RET_SUCCESSFUL;
    length_t file_size        = 0;

    // Check parameter(s)
    if (schedule != NULL)
    {
        // Open schedule device
        return_value = DeviceOpen(&schedule->dev_schedule, DEVICE_TYPE_FILE, schedule->fil_schedule);
        if (return_value == RET_SUCCESSFUL)
        {
            // Open data device
            return_value = DeviceOpen(&schedule->dev_data, DEVICE_TYPE_FILE, schedule->fil_data);
            if (return_value == RET_SUCCESSFUL)
            {
                // Get schedule file size
                return_value = DeviceIoctl(schedule->dev_schedule, IOCTL_FS_GET_SIZE, &file_size, sizeof(length_t));
                if (return_value == RET_SUCCESSFUL)
                {
                    // Check schedule size file is correct
                    if (file_size == SCHEDULE_SIZE)
                    {
                        // Check data size file is correct
                        return_value = DeviceIoctl(schedule->dev_data, IOCTL_FS_GET_SIZE, &file_size, sizeof(length_t));
                        if ((return_value == RET_SUCCESSFUL) && (file_size != PUS11_DATA_TABLE_SIZE))
                        {
                            // Data size doesnt match, issue reset
                            return_value = ResetScheduleAndData(schedule);
                        }
                    }
                    else
                    {
                        // Schedule size doesnt match, issue reset
                        return_value = ResetScheduleAndData(schedule);
                    }
                }
            }
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn              TryPopNextTC(pus11Schedule_t *schedule, pusTC_t *delayed_tc, time_t *next_tc_release_date)
 * @brief           Get delayed TC if there is any available
 * @param[in,out]   schedule Subschedule to pop the TC from
 * @param[out]      delayed_tc              Delayed TC that was freed
 * @param[out]      next_tc_release_date    Next TC release date
 * @retval          #RET_INVALID_PARAM if delayed_tc is null pointer
 * @retval          #RET_NOT_AVAILABLE if there is not delayed tc available
 * @retval          #RET_ERROR if an error occured
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t TryPopNextTC(pus11Schedule_t *schedule, pusTC_t *delayed_tc, time_t *next_tc_release_date)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((schedule != NULL) && (delayed_tc != NULL))
    {
        pusActivity_t freed_activity = { 0 };
        // Get last activity in schedule
        return_value = PopActivityInSchedule(schedule->dev_schedule, &freed_activity, next_tc_release_date);
        if (return_value == RET_SUCCESSFUL)
        {
            pus11Data_t pus11_data = { 0 };
            // Get data from file
            return_value = ReadDataFromTable(schedule, &pus11_data, freed_activity.data);
            if (return_value == RET_SUCCESSFUL)
            {
                // Now we are getting data from the data table
                (void)memcpy((void *)delayed_tc, (void *)&pus11_data.raw_data, PUS11_ACTIVITY_DATA_MAX_SIZE);

                // Then we free data
                (void)memset((void *)&pus11_data.raw_data, 0u, PUS11_ACTIVITY_DATA_MAX_SIZE);
                pus11_data.status = PUS11_DATA_AVAILABLE;

                // Send this updated data to file
                return_value = WriteDataToTable(schedule, &pus11_data, freed_activity.data);
                if (return_value == RET_SUCCESSFUL)
                {
                    pus11DataTableInfo_t pus11_table_info = { 0 };
                    // Get current info before update
                    return_value = ReadTableInfo(schedule, &pus11_table_info);
                    if (return_value == RET_SUCCESSFUL)
                    {
                        // Update data number
                        pus11_table_info.nb_data--;
                        return_value = WriteTableInfo(schedule, &pus11_table_info);
                    }
                }
            }
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn          AddSingleTC(pus11Env_t *pus11_env, uint8_t *tc_data, uint32_t offset,
 *                                uint32_t data_size, pusExecutionError_t *error_code)
 * @brief       Function that adds a single tc to the schedule if its timestamp lies in future
 * @param[in,out]   pus11_env PUS11 environment
 * @param[in]       tc_data Raw TC data buffer
 * @param[in]       offset Current offset in tc_data
 * @param[in]       data_size Total size of this activity (timestamp + TC)
 * @param[out]      error_code Indicates which error has been encountered
 * @retval          #RET_NOT_AVAILABLE if the timestamp is outdated or the table is full
 * @retval          #RET_INVALID_PARAM if the TC cannot be routed
 * @retval          #RET_ERROR if schedule or data table encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t AddSingleTC(pus11Env_t *pus11_env, uint8_t *tc_data, uint32_t offset, uint32_t data_size, pusExecutionError_t *error_code)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Get the current time and the tc's scheduled time
    time_t current_time = GetTime();
    time_t tc_timestamp = BIG_ENDIAN_ARRAY_TO_UINT64(&tc_data[offset]);
    if (current_time <= tc_timestamp)
    {
        // Get schedule id given key (APID + service + subservice of the scheduled TC)
        pus11RoutingKey_t key   = 0u;
        pus11SchedId_t sched_id = 0u;
        return_value            = GetTcRoutingKey(&tc_data[offset + sizeof(time_t)], data_size - sizeof(time_t), &key);
        if (return_value == RET_SUCCESSFUL)
        {
            // Obtain the schedule priority id (high, low) from the extracted key (appid, service, subservice)
            return_value = RouteTC(pus11_env->routing_table, key, &sched_id);
            if ((return_value == RET_SUCCESSFUL) && ((uint32_t)sched_id < pus11_env->nb_schedules))
            {
                // Selects the schedule given its priority id
                pus11Schedule_t *schedule             = &pus11_env->schedules[sched_id];
                pus11DataTableInfo_t pus11_table_info = { 0 };

                // Check if there is still data slots in the data table
                return_value = ReadTableInfo(schedule, &pus11_table_info);
                if ((return_value == RET_SUCCESSFUL) && (pus11_table_info.nb_data < PUS11_MAXIMUM_DATA))
                {
                    // Get an index to the empty data slot
                    pus11DataIndex_t new_data_index = 0u;
                    return_value                    = AllocateDataSlot(schedule, &new_data_index);
                    if (return_value == RET_SUCCESSFUL)
                    {
                        // Prepare incomming data in a data struct
                        pus11Data_t pus11_data = { 0 };
                        (void)memcpy((void *)&pus11_data.raw_data, &tc_data[offset + sizeof(time_t)], data_size - sizeof(time_t));
                        pus11_data.status = PUS11_DATA_UNAVAILABLE;
                        // Update data table with the new received tc
                        return_value = WriteDataToTable(schedule, &pus11_data, new_data_index);
                        if (return_value == RET_SUCCESSFUL)
                        {
                            // Create a schedule activity from the tc data
                            pusActivity_t activity = { 0 };
                            activity.timestamp     = tc_timestamp;
                            activity.data          = new_data_index;

                            // Update the schedule table with the activity
                            return_value = PushActivityInSchedule(schedule->dev_schedule, &activity);
                            if (return_value != RET_SUCCESSFUL)
                            {
                                // Schedule table could not be updated
                                *error_code = PUS_EXECUTION_FAILED;
                            }
                        }
                        else
                        {
                            // Data table could not be updated
                            *error_code = PUS_EXECUTION_FAILED;
                        }
                    }
                    else
                    {
                        // Data slot could not be found
                        *error_code = PUS_EXECUTION_FAILED;
                    }
                }
                else
                {
                    // Device did not open or not enough slots
                    if (return_value == RET_SUCCESSFUL)
                    {
                        // Data table is full, there are no slots
                        return_value = RET_NOT_AVAILABLE;
                    }
                    *error_code = PUS_EXECUTION_FAILED;
                }
            }
            else
            {
                // Tc schedule id not found from key
                return_value = RET_INVALID_PARAM;
                *error_code  = PUS_EXECUTION_UNEXPECTED_DATA;
            }
        }
        else
        {
            // Tc data too short to hold a key
            return_value = RET_INVALID_PARAM;
            *error_code  = PUS_EXECUTION_UNEXPECTED_DATA;
        }
    }
    else
    {
        // Tc schedule's time already passed
        return_value = RET_NOT_AVAILABLE;
        *error_code  = PUS_EXECUTION_UNEXPECTED_DATA;
    }
    return return_value;
}

/**
 * @fn              AllocateDataSlot(pus11Schedule_t *schedule, pus11DataIndex_t *data_index)
 * @brief           This function gets the closest available data from the writing pointer
 * @param[in,out]   schedule Subschedule (schedule + data table)
 * @param[out]      data_index New data index
 * @retval          #RET_INVALID_PARAM if a pointer is NULL
 * @retval          #RET_NOT_AVAILABLE if no data is available
 * @retval          #RET_ERROR if FS has encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t AllocateDataSlot(pus11Schedule_t *schedule, pus11DataIndex_t *data_index)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((schedule != NULL) && (data_index != NULL))
    {
        pus11DataTableInfo_t pus11_table_info = { 0 };
        // First get table info
        returnCode_t test_val = ReadTableInfo(schedule, &pus11_table_info);
        if (test_val == RET_SUCCESSFUL)
        {
            // Initialize data variable and current write index (kept inside the table)
            pus11Data_t pus11_data               = { 0 };
            pus11DataIndex_t current_write_index = pus11_table_info.write_index % PUS11_MAXIMUM_DATA;
            uint32_t nb_checked_slots            = 1u;

            // Get data at current write index
            test_val = ReadDataFromTable(schedule, &pus11_data, current_write_index);

            // Find a new slot if current slot is not available (at most one full circle)
            while ((test_val == RET_SUCCESSFUL) && (pus11_data.status == (uint8_t)PUS11_DATA_UNAVAILABLE) && (nb_checked_slots < PUS11_MAXIMUM_DATA))
            {
                current_write_index = (current_write_index + 1u) % PUS11_MAXIMUM_DATA;
                nb_checked_slots++;

                // Get New data slot
                test_val = ReadDataFromTable(schedule, &pus11_data, current_write_index);
            }

            // Check if no error occured
            if (test_val == RET_SUCCESSFUL)
            {
                // Make sure you haven't gone full circle
                if (pus11_data.status == (uint8_t)PUS11_DATA_UNAVAILABLE)
                {
                    return_value = RET_NOT_AVAILABLE;
                }
                else
                {
                    // Data index receive current index
                    *data_index = current_write_index;

                    // Update available info
                    pus11_table_info.write_index = (current_write_index + 1u) % PUS11_MAXIMUM_DATA;
                    pus11_table_info.nb_data++;
                    // Send it to file
                    test_val = WriteTableInfo(schedule, &pus11_table_info);
                    if (test_val != RET_SUCCESSFUL)
                    {
                        return_value = RET_ERROR;
                    }
                }
            }
            else
            {
                return_value = RET_ERROR;
            }
        }
        else
        {
            return_value = RET_ERROR;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn          ZeroFillDevice(deviceNo_t device, length_t total_size)
 * @brief       Fill a device file with zeros from the beginning
 * @param[in]   device Device to zero fill
 * @param[in]   total_size Total number of bytes to write
 * @retval      #RET_ERROR if write in FS has encountered an error
 * @retval      #RET_SUCCESSFUL else
 */
static returnCode_t ZeroFillDevice(deviceNo_t device, length_t total_size)
{
    returnCode_t return_value                      = RET_SUCCESSFUL;
    data_t zero_filled_data[ZERO_FILLED_DATA_SIZE] = { 0 };
    length_t origin                                = 0u;

    // Set read/write pointer to the beginning of the file
    return_value = DeviceIoctl(device, IOCTL_FS_SEEK, &origin, sizeof(origin));
    if (return_value == RET_SUCCESSFUL)
    {
        // Write 0s in the file
        length_t remaining_bytes = total_size;
        while ((return_value == RET_SUCCESSFUL) && (remaining_bytes > 0u))
        {
            if (remaining_bytes >= ZERO_FILLED_DATA_SIZE)
            {
                return_value     = DeviceWrite(device, (data_t)&zero_filled_data, ZERO_FILLED_DATA_SIZE);
                remaining_bytes -= ZERO_FILLED_DATA_SIZE;
            }
            else
            {
                return_value    = DeviceWrite(device, (data_t)&zero_filled_data, remaining_bytes);
                remaining_bytes = 0u;
            }
        }
    }

    return return_value;
}

/**
 * @fn              ResetScheduleAndData(pus11Schedule_t *schedule)
 * @brief           This function reset schedule and data file (filling them with zeros)
 * @param[in,out]   schedule Subschedule
 * @retval          #RET_ERROR if write in FS has encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t ResetScheduleAndData(pus11Schedule_t *schedule)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if (schedule != NULL)
    {
        // Zero fill schedule file
        return_value = ZeroFillDevice(schedule->dev_schedule, SCHEDULE_SIZE);
        if (return_value == RET_SUCCESSFUL)
        {
            // Zero fill data file
            return_value = ZeroFillDevice(schedule->dev_data, PUS11_DATA_TABLE_SIZE);
        }
    }

    return return_value;
}

/**
 * @fn              ReadTableInfo(pus11Schedule_t *schedule, pus11DataTableInfo_t *pus11_table_info)
 * @brief           Get PUS11 info from data table
 * @param[in,out]   schedule Subschedule
 * @param[out]      pus11_table_info Infos from pus11 table
 * @retval          #RET_INVALID_PARAM if a pointer is null
 * @retval          #RET_ERROR if write in FS has encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t ReadTableInfo(pus11Schedule_t *schedule, pus11DataTableInfo_t *pus11_table_info)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((schedule != NULL) && (pus11_table_info != NULL))
    {
        length_t origin = 0u;
        // Move the read/write pointer to the beginning (where the info table is located)
        returnCode_t test_fs = DeviceIoctl(schedule->dev_data, IOCTL_FS_SEEK, &origin, sizeof(origin));
        if (test_fs == RET_SUCCESSFUL)
        {
            // Then read the info table
            test_fs = DeviceRead(schedule->dev_data, (data_t)pus11_table_info, PUS11_DATA_TABLE_INFO_SIZE);
            if (test_fs != RET_SUCCESSFUL)
            {
                return_value = RET_ERROR;
            }
        }
        else
        {
            return_value = RET_ERROR;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn              WriteTableInfo(pus11Schedule_t *schedule, pus11DataTableInfo_t *pus11_table_info)
 * @brief           Set PUS11 info from data table
 * @param[in,out]   schedule Subschedule
 * @param[in]       pus11_table_info Infos for pus11 table
 * @retval          #RET_INVALID_PARAM if a pointer is null
 * @retval          #RET_ERROR if write in FS has encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t WriteTableInfo(pus11Schedule_t *schedule, pus11DataTableInfo_t *pus11_table_info)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((schedule != NULL) && (pus11_table_info != NULL))
    {
        length_t origin = 0u;
        // Move the read/write pointer to the beginning (where the info table is located)
        returnCode_t test_fs = DeviceIoctl(schedule->dev_data, IOCTL_FS_SEEK, &origin, sizeof(origin));
        if (test_fs == RET_SUCCESSFUL)
        {
            // Then write the info table
            test_fs = DeviceWrite(schedule->dev_data, (data_t)pus11_table_info, PUS11_DATA_TABLE_INFO_SIZE);
            if (test_fs != RET_SUCCESSFUL)
            {
                return_value = RET_ERROR;
            }
        }
        else
        {
            return_value = RET_ERROR;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn              ReadDataFromTable(pus11Schedule_t *schedule, pus11Data_t *pus11_data, pus11DataIndex_t data_index)
 * @brief           Get PUS11 data from data table
 * @param[in,out]   schedule Subschedule (schedule + data table devices)
 * @param[out]      pus11_data Data from pus11 table
 * @param[in]       data_index Data index
 * @retval          #RET_INVALID_PARAM if a pointer is null
 * @retval          #RET_ERROR if write in FS has encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t ReadDataFromTable(pus11Schedule_t *schedule, pus11Data_t *pus11_data, pus11DataIndex_t data_index)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((schedule != NULL) && (pus11_data != NULL))
    {
        // Move the read/write pointer to the desired data field
        length_t offset = PUS11_DATA_TABLE_INFO_SIZE + (data_index * PUS11_MAXIMUM_DATA_SIZE); // cppcheck-suppress misra-c2012-10.7; False positive,
                                                                                               // there is no wider type arithmetic conversion,
                                                                                               // (data_index * PUS11_MAXIMUM_DATA_SIZE) is a uint32_t
        returnCode_t test_fs = DeviceIoctl(schedule->dev_data, IOCTL_FS_SEEK, &offset, sizeof(offset));
        if (test_fs == RET_SUCCESSFUL)
        {
            // Then read data in table
            test_fs = DeviceRead(schedule->dev_data, (data_t)pus11_data, PUS11_MAXIMUM_DATA_SIZE);
            if (test_fs != RET_SUCCESSFUL)
            {
                return_value = RET_ERROR;
            }
        }
        else
        {
            return_value = RET_ERROR;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @fn              WriteDataToTable(pus11Schedule_t *schedule, pus11Data_t *pus11_data, pus11DataIndex_t data_index)
 * @brief           Set PUS11 data from data table
 * @param[in,out]   schedule Subschedule
 * @param[in]       pus11_data Data for pus11 table
 * @param[in]       data_index Data index
 * @retval          #RET_INVALID_PARAM if a pointer is null
 * @retval          #RET_ERROR if write in FS has encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t WriteDataToTable(pus11Schedule_t *schedule, pus11Data_t *pus11_data, pus11DataIndex_t data_index)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((schedule != NULL) && (pus11_data != NULL))
    {
        // Move the read/write pointer to the desired data field
        length_t offset = PUS11_DATA_TABLE_INFO_SIZE + (data_index * PUS11_MAXIMUM_DATA_SIZE); // cppcheck-suppress misra-c2012-10.7; False positive,
                                                                                               // there is no wider type arithmetic conversion,
                                                                                               // (data_index * PUS11_MAXIMUM_DATA_SIZE) is a uint32_t
        returnCode_t test_fs = DeviceIoctl(schedule->dev_data, IOCTL_FS_SEEK, &offset, sizeof(offset));
        if (test_fs == RET_SUCCESSFUL)
        {
            // Then write data in table
            test_fs = DeviceWrite(schedule->dev_data, (data_t)pus11_data, PUS11_MAXIMUM_DATA_SIZE);
            if (test_fs != RET_SUCCESSFUL)
            {
                return_value = RET_ERROR;
            }
        }
        else
        {
            return_value = RET_ERROR;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}