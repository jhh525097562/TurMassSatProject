#ifndef PARAM_RECORD_H
#define PARAM_RECORD_H
#include "fpga_param_store.h"
#define PARAM_RECORD_SIZE 256U
#define PARAM_RECORD_MAGIC 0x4D595034UL
#define PARAM_COMMIT_MAGIC 0x434F4D54UL
uint32_t ParamRecord_Crc32(const uint8_t *data, uint32_t length);
void ParamRecord_Defaults(FpgaStoredParams *params);
int ParamRecord_Validate(const FpgaStoredParams *params);
int ParamRecord_Encode(const FpgaStoredParams *params, uint64_t sequence,
                       uint8_t record[PARAM_RECORD_SIZE]);
int ParamRecord_Decode(const uint8_t record[PARAM_RECORD_SIZE],
                       FpgaStoredParams *params, uint64_t *sequence);
/* 0 = unknown/invalid, 1..3 = accepted legacy schema. */
int ParamRecord_DecodeLegacy(const uint8_t *record, uint32_t available,
                             FpgaStoredParams *params, uint32_t *sequence);
int ParamRecord_Equal(const FpgaStoredParams *a, const FpgaStoredParams *b);
#endif
