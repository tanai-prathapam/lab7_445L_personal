#include <stdint.h>
#include <string.h>
#include "IdStore.h"

static char ids[IDSTORE_MAX_IDS][IDSTORE_MAX_LEN + 1u];
static uint32_t idCount = 0u;

int IsValidIDFormat(const char *barcode){
  uint32_t i;
  if(strlen(barcode) != IDSTORE_ID_LENGTH) return 0;
  for(i = 0u; i < IDSTORE_ID_LENGTH; i++){
    if(i == 6u){
      if(barcode[i] != ' ') return 0;
    }else if((barcode[i] < '0') || (barcode[i] > '9')){
      return 0;
    }
  }
  return 1;
}

int IsAdminID(const char *barcode){
  // return strcmp(barcode, ALEENA) == 0 || strcmp(barcode, JONATHAN) == 0 ||
  //        strcmp(barcode, EGAN) == 0   || strcmp(barcode, TANAI) == 0;
   return strcmp(barcode, ALEENA) == 0 || strcmp(barcode, JONATHAN) == 0 || strcmp(barcode, TANAI) == 0;
}

int IsFirstTimeID(const char *barcode){
  uint32_t i;
  for(i = 0u; i < idCount; i++){
    if(strcmp(ids[i], barcode) == 0) return 0;
  }
  return 1;
}

int StoreID(const char *barcode){
  if(strlen(barcode) > IDSTORE_MAX_LEN) return 0;
  if(idCount >= IDSTORE_MAX_IDS) return 0;
  strcpy(ids[idCount++], barcode);
  return 1;
}

void IdStore_Clear(void){
  idCount = 0u;
}
