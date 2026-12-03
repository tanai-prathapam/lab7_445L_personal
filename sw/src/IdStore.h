#ifndef ID_STORE_H
#define ID_STORE_H

// RAM-only record of IDs that have already dispensed. Lost on reset.
// TODO: replace the backing store with the SD card (SlaveSdFiles) later;
// keep these function signatures so UC1 does not change.

#define ALEENA   "6008619008057966"
#define JONATHAN "6008619008014108"
#define EGAN     "6008619008118271"
#define TANAI    "6008619008019065"

#define IDSTORE_MAX_IDS 200u
#define IDSTORE_MAX_LEN 64u   // matches BARCODE_MAX_LENGTH

#define IDSTORE_ID_LENGTH 16u   // "dddddddddddddddd"

int IsValidIDFormat(const char *barcode); // 1 = 6 digits, space, 10 digits
int IsAdminID(const char *barcode);       // 1 = admin card
int IsFirstTimeID(const char *barcode);   // 1 = not yet used
int StoreID(const char *barcode);         // 1 = stored, 0 = full/invalid
void IdStore_Clear(void);                 // admin reset
unsigned long IdStore_Count(void);        // number of stored IDs

#endif
