/**
 * @file    pus15.c
 * @author  Matteo Planchet, Arthur Morain
 * @brief   Source file for PUS 15 functions (On-board storage and retrieval)
 *
 * @copyright Copyright (c) TOLOSAT 2026
 * SPDX-License-Identifier: Apache-2.0
 */

/******************************* Include Files *******************************/

#include <string.h>

#include "kernel.h"
#include "services/pus15.h"

/***************************** Macros Definitions ****************************/

#define ZERO_FILLED_DATA_SIZE 512u /**< Size of zero filled data (used for reset purposes) */

/*************************** Functions Declarations **************************/

/*************************** Variables Definitions ***************************/

/*************************** Functions Definitions ***************************/

/**
 * @copydoc InitS15
 */
returnCode_t InitS15(pus15Env_t *pus15_env)
{
    returnCode_t return_value = RET_SUCCESSFUL;
    length_t file_size        = 0;

    // Check parameter(s)
    if (pus15_env != NULL)
    {
        // Initialise the devices
        return_value = DeviceOpen(&pus15_env->dev_pus15, DEVICE_TYPE_FILE, pus15_env->fil_pus15);
        if (return_value == RET_SUCCESSFUL)
        {
            return_value = DeviceOpen(&pus15_env->dev_tm_retrieval, DEVICE_TYPE_BUFFER, TM_RETRIEVED);
            if (return_value == RET_SUCCESSFUL)
            {
                // Check if pus15 file is complete
                return_value = DeviceIoctl(pus15_env->dev_pus15, IOCTL_FS_GET_SIZE, &file_size, sizeof(length_t));
                if (return_value == RET_SUCCESSFUL)
                {
                    if (file_size == PUS15_TABLE_SIZE)
                    {
                        // Pus15 file is complete
                        return_value = RET_SUCCESSFUL;
                    }
                    else
                    {
                        // Pus15 file is incomplete
                        return_value = ResetIndexAndData(pus15_env);
                    }
                }
            }
            else
            {
                // Pus15 file is incomplete
                return_value = ResetIndexAndData(pus15_env);
            }
        }

        if (return_value == RET_SUCCESSFUL)
        {
            pus15_env->status = PUS_INITIALIZED;
        }
        else
        {
            pus15_env->status = PUS_ERROR;
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

returnCode_t AccessPacketStoreInfo(pus15Env_t *pus15Env_t, deviceNo_t device, pus15PacketStoreInfo_t *packet_store_info, bool write)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    if (pus15Env_t != NULL && data != NULL)
    {
        // Acquire mutex for PUS15 files
        return_value = AcquireMutex(PUS15_FILES_MUTEX);

        if (return_value == RET_SUCCESSFUL)
        {
            // Set the read/write pointer to the beginning of the file
            length_t offset = 0u;
            return_value    = DeviceIoctl(device, IOCTL_FS_SEEK, &offset, sizeof(length_t));

            if (return_value == RET_SUCCESSFUL)
            {
                if (write)
                {
                    // Write packet store info to file header
                    return_value = DeviceWrite(device, (data_t)packet_store_info, sizeof(pus15PacketStoreInfo_t));
                }
                else
                {
                    // Read packet store info from file header
                    return_value = DeviceRead(device, (data_t)packet_store_info, sizeof(pus15PacketStoreInfo_t));
                }
            }
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    ReleaseMutex(PUS15_FILES_MUTEX);
    return return_value;
}

returnCode_t SetPacketStoreInfo(pus15Env_t *pus15Env_t, pus15PacketStoreInfo_t *packet_store_info)
{
    return AccessPacketStoreInfo(pus15Env_t, pus15Env_t->dev_pus15, packet_store_info, true);
}

returnCode_t GetPacketStoreInfo(pus15Env_t *pus15Env_t, pus15PacketStoreInfo_t *packet_store_info)
{
    return AccessPacketStoreInfo(pus15Env_t, pus15Env_t->dev_pus15, packet_store_info, false);
}

returnCode_t GetEntryAtIndex(pus15Env_t *pus15_env, pus15PacketStoreEntry_t *entry, pus15Index_t data_index)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((pus15_env != NULL) && (entry != NULL))
    {
        // Move the read/write pointer to the desired data field
        length_t offset = sizeof(pus15PacketStoreInfo_t) + (data_index * sizeof(pus15PacketStoreEntry_t));
        return_value    = DeviceIoctl(pus15_env->dev_pus15_data, IOCTL_FS_SEEK, &offset, sizeof(offset));
        if (return_value == RET_SUCCESSFUL)
        {
            // Then read data in table
            return_value = DeviceRead(pus15_env->dev_pus15_data, (data_t)entry, sizeof(pus15PacketStoreEntry_t));
            if (return_value != RET_SUCCESSFUL)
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

returnCode_t SetEntryAtIndex(pus15Env_t *pus15_env, pus15PacketStoreEntry_t *entry, pus15Index_t data_index)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if ((pus15_env != NULL) && (entry != NULL))
    {
        // Move the read/write pointer to the desired data field
        length_t offset      = sizeof(pus15PacketStoreInfo_t) + (data_index * sizeof(pus15PacketStoreEntry_t));
        returnCode_t test_fs = DeviceIoctl(pus15_env->dev_pus15_data, IOCTL_FS_SEEK, &offset, sizeof(offset));
        if (test_fs == RET_SUCCESSFUL)
        {
            // Then write data in table
            test_fs = DeviceWrite(pus15_env->dev_pus15_data, (data_t)entry, sizeof(pus15PacketStoreEntry_t));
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

returnCode_t AllocateDataSlot(pus15Env_t *pus15_env, pus15PacketStoreInfo_t *index_info, pus15Index_t *data_index)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    if ((pus15_env != NULL) && (data_index != NULL))
    {
        pus15PacketStoreInfo_t packet_store_info = { 0 };
        return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

        if (return_value == RET_SUCCESSFUL)
        {
            pus15Index_t current_write_index = packet_store_info.write_index;

            // Packet store is not full, we can look for the next available slot
            pus15PacketStoreEntry_t packet_store_entry = { 0 };
            return_value                               = GetEntryAtIndex(pus15_env, &packet_store_entry, current_write_index);

            // Check if the packet store is full
            if (packet_store_info.nb_data < PUS15_MAXIMUM_PACKET_STORE_LENGTH)
            {
                if (return_value == RET_SUCCESSFUL)
                {
                    // Find a new slot if current slot is not available (PUS15_ENTRY_STATUS_UNAVAILABLE)
                    // while avoiding infinite loops by checking if we have looped back to the original write index
                    while ((return_value == RET_SUCCESSFUL) && (packet_store_entry.status != PUS15_ENTRY_STATUS_UNAVAILABLE)
                           && (current_write_index != packet_store_info.write_index))
                    {
                        if (current_write_index == PUS15_MAXIMUM_PACKET_STORE_LENGTH)
                        {
                            current_write_index = 0u;
                        }
                        else
                        {
                            current_write_index++;
                        }
                        return_value = GetEntryAtIndex(pus15_env, &packet_store_entry, current_write_index);
                    }
                }
            }
            else
            {
                // Packet store is full, we need to check the type of packet store
                if ((current_write_index != packet_store_info.write_index) && (packet_store_entry.status == PUS15_ENTRY_STATUS_UNAVAILABLE))
                {
                    if (index_info->type == PUS15_PACKET_STORE_TYPE_BOUNDED)
                    {
                        // In bounded mode, if the packet store is full, return an error
                        return_value = RET_NOT_AVAILABLE;
                    }
                    else if (index_info->type == PUS15_PACKET_STORE_TYPE_CIRCULAR)
                    {
                        // In circular mode, overwrite the oldest entry
                        current_write_index = index_info->oldest_entry_index;
                    }
                }
            }

            if (return_value == RET_SUCCESSFUL)
            {
                // We got a valid slot, return the index
                *data_index = current_write_index;

                // Update the packet store info with the new write index and increment the number of entries
                packet_store_info.write_index = current_write_index;
                packet_store_info.nb_entries++;
                return_value = SetPacketStoreInfo(pus15_env, &packet_store_info);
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
 * @fn InsertEntryAtIndex(pus15Env_t *pus15_env, pus15PacketStoreEntry_t *new_entry, pus15Index_t *new_entry_index)
 * @brief Insert a new entry in the linked list (comparing items by timestamp)
 *
 * @param[in,out] pus15_env PUS15 environment
 * @param[in,out] new_entry Entry to insert
 * @param[in,out] new_entry_index Index of the entry to insert
 * @return returnCode_t
 */
returnCode_t InsertEntryInLinkedList(pus15Env_t *pus15_env, pus15PacketStoreEntry_t *new_entry, pus15Index_t *new_entry_index)
{
    returnCode_t return_value                = RET_SUCCESSFUL;
    pus15PacketStoreInfo_t packet_store_info = { 0 };
    return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

    pus15Index_t previous_index = new_entry_index;
    pus15Index_t current_index  = packet_store_info.oldest_entry_index;

    pus15PacketStoreEntry_t current_entry = { 0 };

    return_value = GetEntryAtIndex(pus15_env, &current_entry, current_index);

    if (return_value == RET_SUCCESSFUL)
    {
        // Traverse the linked list to find the correct position based on timestamp
        while (new_entry->timestamp < current_entry.timestamp)
        {
            if (return_value == RET_SUCCESSFUL)
            {
                // Go to the next entry
                current_index = current_entry.next;
                return_value  = GetEntryAtIndex(pus15_env, &current_entry, current_index);
            }
        }

        // Allocate a data slot for the new entry
        return_value = AllocateDataSlot(pus15_env, &packet_store_info, new_entry_index);

        if (return_value == RET_SUCCESSFUL)
        {
            // Update previous entry next
            new_entry->next    = current_entry.next;
            current_entry.next = new_entry_index;

            // Update both entries in the linked list
            return_value = SetEntryAtIndex(pus15_env, &current_entry, current_index);

            if (return_value == RET_SUCCESSFUL)
            {
                return_value = SetEntryAtIndex(pus15_env, new_entry, new_entry_index);
            }
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

returnCode_t AddTmToPacketStore(pus15Env_t *pus15_env, pusTM_t *tm)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    if ((pus15_env != NULL) && (tm != NULL))
    {
        if (pus15_env->status == PUS_INITIALIZED)
        {
            // Get the packet store index info
            pus15PacketStoreInfo_t packet_store_info = { 0 };
            return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

            if (return_value == RET_SUCCESSFUL && packet_store_info.status == PUS15_PACKET_STORE_ENABLED)
            {
                pus15Index_t new_entry_index = 0;

                // Allocate a new data slot for the TM packet
                return_value = AllocateDataSlot(pus15_env, &packet_store_info, &new_entry_index);

                if (return_value == RET_SUCCESSFUL)
                {
                    // Create a new entry for the TM packet
                    pus15PacketStoreEntry_t new_entry = { .timestamp = tm->tm_header.timestamp, .next = NULL };

                    // Copy the TM packet data into the new entry
                    (void)memcpy((void *)new_entry.raw_data, (const void *)tm, sizeof(pusTM_t));

                    // Write the new entry in the packet store
                    return_value = SetEntryAtIndex(pus15_env, &new_entry, new_entry_index);

                    if (return_value == RET_SUCCESSFUL)
                    {
                        InsertEntryInLinkedList(pus15_env, &new_entry, &new_entry_index);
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
 * @fn RemoveEntryAtIndex(pus15Env_t *pus15_env, pus15Index_t index, pusTM_t *tm)
 * @brief Remove entry from the packet store at the specified index
 * @param[in,out] pus15_env PUS15 environment
 * @param[in] index Index of the entry to remove
 * @param[in,out] tm TM that we are removing
 * @retval #RET_INVALID_PARAM if pus15_env is NULL
 * @retval #RET_INVALID_PARAM if PUS15 is not initialized
 * @retval #RET_SUCCESSFUL else
 */
static returnCode_t RemoveEntryAtIndex(pus15Env_t *pus15_env, pus15Index_t index, pusTM_t *tm)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    if ((pus15_env != NULL) && (index < PUS15_MAXIMUM_PACKET_STORE_LENGTH))
    {
        // Check if pus15 is initialized
        if (pus15_env->status == PUS_INITIALIZED)
        {
            pus15PacketStoreEntry_t entry          = { 0 };
            pus15PacketStoreEntry_t previous_entry = { 0 };
            pus15Index_t previous_entry_index      = 0;

            // Retrieve the entry to be deleted and its previous entry
            return_value = GetPreviousEntryAtIndex(pus15_env, &previous_entry, &entry, index, &previous_entry_index);

            if (return_value == RET_SUCCESSFUL)
            {
                // Mark the entry as unavailable
                entry.status = PUS15_ENTRY_STATUS_UNAVAILABLE;
                return_value = SetEntryAtIndex(pus15_env, &entry, index);

                // Copy the TM of the entry in the inout parameter
                if (tm != NULL)
                {
                    (void)memcpy(tm, entry.raw_data, sizeof(pusTM_t));
                }

                // Remove the packet store entry from the linked list
                previous_entry.next = entry.next;
                return_value        = SetEntryAtIndex(pus15_env, &previous_entry, previous_entry_index);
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
 * @fn GetPreviousEntryAtIndex(pus15Env_t *pus15_env, pus15PacketStoreEntry_t *previous_entry, pus15PacketStoreEntry_t *entry, pus15Index_t index,
 * pus15Index_t *previous_index)
 * @brief Get the previous entry and the entry at index in the linked list.
 * @param[in,out] pus15_env PUS15 environment
 * @param[in,out] previous_entry Previous entry
 * @param[in,out] entry Entry at index
 * @param[in] index Index of the TM packet to remove
 * @param[in,out] previous_index Index of the previous entry
 * @retval #RET_INVALID_PARAM if pus15_env is NULL
 * @retval #RET_INVALID_PARAM if PUS15 is not initialized
 * @retval #RET_SUCCESSFUL else
 */
static returnCode_t GetPreviousEntryAtIndex(pus15Env_t *pus15_env, pus15PacketStoreEntry_t *previous_entry, pus15PacketStoreEntry_t *entry,
                                            pus15Index_t index, pus15Index_t *previous_index)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameters
    if ((pus15_env != NULL) && (index < PUS15_MAXIMUM_PACKET_STORE_LENGTH))
    {
        // Check if pus15 is initialized
        if (pus15_env->status == PUS_INITIALIZED)
        {
            // Get the packet store index info
            pus15PacketStoreInfo_t packet_store_info = { 0 };
            return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

            if (return_value == RET_SUCCESSFUL && packet_store_info.status == PUS15_PACKET_STORE_ENABLED)
            {
                // Retrieve the Index of the oldest packet store index entry
                pus15Index_t ind = packet_store_info.oldest_entry_index;

                // Retrieve the Entry at current_index in order to check if status is available
                // and next is the index we are looking for.
                do
                {
                    // Move the read/write pointer to the desired data field
                    length_t offset = sizeof(pus15PacketStoreInfo_t) + (ind * sizeof(pus15PacketStoreEntry_t));
                    return_value    = DeviceIoctl(pus15_env->dev_pus15_data, IOCTL_FS_SEEK, &offset, sizeof(offset));

                    if (return_value == RET_SUCCESSFUL)
                    {
                        // Then read data in table
                        return_value = DeviceRead(pus15_env->dev_pus15_data, (data_t)previous_entry, sizeof(pus15PacketStoreEntry_t));
                        if (return_value != RET_SUCCESSFUL)
                        {
                            return_value = RET_ERROR;
                        }

                        if (previous_entry->status == PUS15_ENTRY_STATUS_UNAVAILABLE)
                        {
                            return_value = RET_ERROR;
                        }
                    }

                    previous_index = ind;
                    ind            = previous_entry->next;
                } while ((ind != index));

                // Move the read/write pointer to the entry we want to remove
                length_t offset = sizeof(pus15PacketStoreInfo_t) + (ind * sizeof(pus15PacketStoreEntry_t));
                return_value    = DeviceIoctl(pus15_env->dev_pus15_data, IOCTL_FS_SEEK, &offset, sizeof(offset));

                if (return_value == RET_SUCCESSFUL)
                {
                    // Then read data in table
                    return_value = DeviceRead(pus15_env->dev_pus15_data, (data_t)entry, sizeof(pus15PacketStoreEntry_t));
                    if (return_value != RET_SUCCESSFUL)
                    {
                        return_value = RET_ERROR;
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
}

/**
 * @fn             SetPacketStoreStatus(pus15Env_t *pus15_env, pus15PacketStoreStatus_t new_status)
 * @brief          Function that sets the PUS15 packet store status
 * @param[in,out]  pus15_env PUS15 environment
 * @param[in]      new_status New status to apply (PUS15_PACKET_STORE_ENABLED or PUS15_PACKET_STORE_DISABLED)
 * @retval         #RET_INVALID_PARAM if pus15_env is NULL
 * @retval         #RET_INVALID_PARAM if PUS15 is not initialized
 * @retval         #RET_SUCCESSFUL else
 */
static returnCode_t SetPacketStoreStatus(pus15Env_t *pus15_env, pus15PacketStoreStatus_t new_status)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if (pus15_env != NULL)
    {
        // Check if pus15 is initialized
        if (pus15_env->status == PUS_INITIALIZED)
        {
            // Get the packet store index info
            pus15PacketStoreInfo_t packet_store_info = { 0 };
            return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);
            // Set PUS15 status
            packet_store_info.status = new_status;
            return_value             = SetPacketStoreInfo(pus15_env, &packet_store_info);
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
 * @fn             SetPacketStoreType(pus15Env_t *pus15_env, pus15PacketStoreType_t new_type)
 * @brief          Function that sets the PUS15 packet store type
 * @param[in,out]  pus15_env PUS15 environment
 * @param[in]      new_type New type to apply (PUS15_PACKET_STORE_TYPE_CIRCULAR or PUS15_PACKET_STORE_TYPE_BOUNDED)
 * @retval         #RET_INVALID_PARAM if pus15_env is NULL
 * @retval         #RET_INVALID_PARAM if PUS15 is not initialized
 * @retval         #RET_SUCCESSFUL else
 */
static returnCode_t SetPacketStoreType(pus15Env_t *pus15_env, pus15PacketStoreType_t new_type)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if (pus15_env != NULL)
    {
        // Check if pus15 is initialized
        if (pus15_env->status == PUS_INITIALIZED)
        {
            // Get the packet store index info
            pus15PacketStoreInfo_t packet_store_info = { 0 };
            return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);
            // Set PUS15 type
            packet_store_info.type = new_type;
            return_value           = SetPacketStoreInfo(pus15_env, &packet_store_info);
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

// TODO: when PUS11 is updated, make this function generic https://github.com/TOLOSAT/flight-software/issues/138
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
 * @fn              ResetIndexAndData(pus15Env_t *pus15_env)
 * @brief           This function reset index and data file (filling them with zeros)
 * @param[in,out]   pus15_env PUS15 environment
 * @retval          #RET_ERROR if write in FS has encountered an error
 * @retval          #RET_SUCCESSFUL else
 */
static returnCode_t ResetIndexAndData(pus15Env_t *pus15_env)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Check parameter(s)
    if (pus15_env != NULL)
    {
        // Zero fill index file
        return_value = ZeroFillDevice(pus15_env->dev_pus15_index, PUS15_INDEX_TABLE_SIZE);

        // Write packet store info in index file header
        if (return_value == RET_SUCCESSFUL)
        {
            // Initialize the packet store info
            pus15PacketStoreInfo_t packet_store_info = { id                       = "MAIN",
                                                         type                     = PUS15_PACKET_STORE_TYPE_CIRCULAR,
                                                         status                   = PUS15_PACKET_STORE_DISABLED,
                                                         by_time_retrieval_status = PUS15_BY_TIME_RETRIEVAL_DISABLED,
                                                         length                   = PUS15_MAXIMUM_PACKET_STORE_LENGTH,
                                                         nb_entries               = 0u,
                                                         write_cursor             = 0u,
                                                         oldest_entry             = NULL };

            pus15_env->packet_store.packet_store_info = packet_store_info;

            return_value = SetPacketStoreInfo(pus15_env, &packet_store_info);
        }
    }

    return return_value;
}

/**
 * @copydoc ExecuteS15SS1
 */
returnCode_t ExecuteS15SS1(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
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

        // Set packet store status to enabled
        return_value = SetPacketStoreStatus((pus15Env_t *)env, PUS15_PACKET_STORE_ENABLED);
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
 * @copydoc ExecuteS15SS2
 */
returnCode_t ExecuteS15SS2(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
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

        // Set packet store status to disabled
        return_value = SetPacketStoreStatus((pus15Env_t *)env, PUS15_PACKET_STORE_DISABLED);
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
 * @copydoc ExecuteS15SS9
 */
returnCode_t ExecuteS15SS9(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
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
        pus15Env_t *pus15_env = (pus15Env_t *)env;

        pus15PacketStoreInfo_t packet_store_info = { 0 };
        return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

        if (return_value == RET_SUCCESSFUL)
        {
            // Check if pus15 is initialized and packet store is enabled
            if ((pus15_env->status == PUS_INITIALIZED) && (packet_store_info.status == PUS15_PACKET_STORE_ENABLED))
            {
                // Acquire mutex for PUS15 files
                return_value = AcquireMutex(PUS15_FILES_MUTEX);

                //! For now there is only one packet store, so we assume there's only one data entry in the TC.
                //! We assume N=1, so we skip the first 2 bytes (N field).
                pusData_t *tc_packet_store_data = &tc->data[sizeof(pusNField_t)];

                // Retrieve packet store ID from TC data (since we only have one packet store, we don't check the ID for now)
                char packet_store_id[PUS15_PACKET_STORE_ID_SIZE] = { 0 };
                memcpy(packet_store_id, tc_packet_store_data, PUS15_PACKET_STORE_ID_SIZE);

                // Retrieval priority not implemented yet, it's optional so we don't check it for now.

                // Retrieve from time (in CUC format)
                time_t from_time = { 0 };
                memcpy(&from_time, &tc_packet_store_data[PUS15_PACKET_STORE_ID_SIZE], sizeof(time_t));

                // Retrieve stop time (in CUC format)
                time_t stop_time = { 0 };
                memcpy(&stop_time, &tc_packet_store_data[PUS15_PACKET_STORE_ID_SIZE + sizeof(time_t)], sizeof(time_t));

                pus15PacketStoreEntry_t *current_entry = packet_store_info.oldest_entry_index;

                // Send the TMs between from_time and stop_time to the TmSender while the by-time-range retrieval is enabled
                while ((current_entry->timestamp <= stop_time) && (current_entry != NULL)
                       && (packet_store_info.by_time_retrieval_status == PUS15_BY_TIME_RETRIEVAL_ENABLED))
                {
                    if (current_entry->timestamp >= from_time)
                    {
                        pusTM_t tm = { 0 };
                        (void)memcpy(&tm, current_entry->raw_data, sizeof(pusTM_t));
                        // Send the TM to the TmSender via his specified buffer (TM_RETRIEVAL)
                        return_value = DeviceWrite(&pus15_env->dev_tm_retrieval, (data_t)&tm, TM_MAX_SIZE);
                    }
                    current_entry = current_entry->next;
                }
            }
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    ReleaseMutex(PUS15_FILES_MUTEX);
    return return_value;
}

/**
 * @copydoc ExecuteS15SS11
 */
returnCode_t ExecuteS15SS11(void *env, pucTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Unused Parameters
    (void)(tm);

    // Check parameter(s)
    if ((env != NULL) && (tc != NULL) && (error_code != NULL))
    {
        // Error Code Initialization
        *error_code = PUS_EXECUTION_NO_ERROR;

        // Get environment
        pus15Env_t *pus15_env = (pus15Env_t *)env;

        pus15PacketStoreInfo_t packet_store_info = { 0 };
        return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

        // Check if pus15 is initialized and packet store is enabled
        if ((pus15_env->status == PUS_INITIALIZED) && (packet_store_info.status == PUS15_PACKET_STORE_ENABLED))
        {
            // Retrieve the data from the TC
            pusData_t *packet_store_data = &tc->data[sizeof(pusNField_t)];

            // Retrieve packet store ID from TC data (since we only have one packet store, we don't check the ID for now)
            char packet_store_id[PUS15_PACKET_STORE_ID_SIZE] = { 0 };
            memcpy(packet_store_id, packet_store_data, PUS15_PACKET_STORE_ID_SIZE);

            // Retrieve the specified time from the TC data (in CUC format)
            time_t specified_time = { 0 };
            memcpy(&specified_time, &packet_store_data[PUS15_PACKET_STORE_ID_SIZE], sizeof(time_t));

            // Erase all entries in the packet store that are older than the specified_time.
            pus15PacketStoreIndexEntry_t *oldest_entry = packet_store_info.oldest_entry_index;

            while ((oldest_entry->timestamp <= specified_time) && (oldest_entry != NULL))
            {
                *packet_store_info.oldest_entry_index = *oldest_entry->next;
                SetPacketStoreInfo(pus15_env, &packet_store_info);
                oldest_entry = oldest_entry->next;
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
 * @copydoc ExecuteS15SS17
 */
returnCode_t ExecuteS15SS17(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
{
    returnCode_t return_value = RET_SUCCESSFUL;

    // Unused Parameters
    (void)(tm);

    // Check parameter(s)
    if ((env != NULL) && (tc != NULL) && (error_code != NULL))
    {
        // Error Code Initialization
        *error_code = PUS_EXECUTION_NO_ERROR;

        // Get environment
        pus15Env_t *pus15_env                    = (pus15Env_t *)env;
        pus15PacketStoreInfo_t packet_store_info = { 0 };
        return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

        // Check if pus15 is initialized and packet store is enabled
        if ((pus15_env->status == PUS_INITIALIZED) && (packet_store_info.status == PUS15_PACKET_STORE_ENABLED))
        {
            SetPacketStoreStatus(pus15_env, PUS15_PACKET_STORE_DISABLED);
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc ExecuteS15SS18
 */
returnCode_t ExecuteS15SS18(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
{
    returnCode_t return_value         = RET_SUCCESSFUL;
    sppHeader_t spp_header_buffer     = { 0 };
    pusData_t data[S15SS18_DATA_SIZE] = { 0 };

    // Check parameter(s)
    if ((tc != NULL) && (env != NULL) && (error_code != NULL))
    {
        // Error code Initialization
        *error_code = PUS_EXECUTION_NO_ERROR;

        // Get environment
        pus15Env_t *pus15_env                    = (pus15Env_t *)env;
        pus15PacketStoreInfo_t packet_store_info = { 0 };
        return_value                             = GetPacketStoreInfo(pus15_env, &packet_store_info);

        // Check if pus15 is initialized
        if (pus15_env->status == PUS_INITIALIZED)
        {
            // Set up headers
            spp_header_buffer.packet_id               = HALF_WORD_BYTE_SWAP(tc->spp_header.packet_id);
            spp_header_buffer.packet_sequence_control = HALF_WORD_BYTE_SWAP(tc->spp_header.packet_sequence_control);

            // Set up data
            // N | Packet Store ID | Packet Store Status |
            // Packet Store Open Retrieval Status | Packet Store By Time Range Retrieval Status
            uint32_t index = 0u;

            // N = 1
            data[index++] = 1u;

            // Packet Store ID (8 bytes)
            memcpy(&data[index], packet_store_info.id, PUS15_PACKET_STORE_ID_SIZE);

            index += PUS15_PACKET_STORE_ID_SIZE;

            // Packet Store Status
            data[index++] = (uint8_t)packet_store_info.status;

            // Packet Store Open Retrieval Status
            // Currently always disabled
            data[index++] = 0u;

            // Packet Store By-Time-Range Retrieval Status
            data[index++] = (uint8_t)packet_store_info.by_time_retrieval_status;

            // Build TM
            return_value = BuildTM(tm, 15u, 19u, (pusData_t *)&data, S15SS18_DATA_SIZE);
        }
    }
    else
    {
        return_value = RET_INVALID_PARAM;
    }

    return return_value;
}

/**
 * @copydoc ExecuteS15SS26
 */
returnCode_t ExecuteS15SS26(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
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

        // Set packet store type to circular
        return_value = SetPacketStoreType((pus15Env_t *)env, PUS15_PACKET_STORE_TYPE_CIRCULAR);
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
 * @copydoc ExecuteS11SS27
 */
returnCode_t ExecuteS15SS27(void *env, pusTC_t *tc, pusTM_t *tm, pusExecutionError_t *error_code)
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

        // Set packet store type to bounded
        return_value = SetPacketStoreType((pus15Env_t *)env, PUS15_PACKET_STORE_TYPE_BOUNDED);
        if (return_value != RET_SUCCESSFUL)
        {
            *error_code = PUS_EXECUTION_UNAVAILABLE;
        }

        else
        {
            return_value = RET_INVALID_PARAM;
        }

        return return_value;
    }
