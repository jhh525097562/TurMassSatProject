#ifndef PARAM_RECORD_H
#define PARAM_RECORD_H
#include "fpga_param_store.h"

#define PARAM_RECORD_SIZE 256U
#define PARAM_RECORD_MAGIC 0x4D585034UL /* MXP4, distinct from Y's MYP4 */
#define PARAM_COMMIT_MAGIC 0x434F4D54UL
typedef struct {
    FpgaStoredParams params;
    uint32_t resetCount;
    uint8_t hasParams;
} ParamSnapshot;

uint32_t ParamRecord_Crc32(const uint8_t *data, uint32_t length);
void ParamRecord_Defaults(FpgaStoredParams *params);
int ParamRecord_Validate(const FpgaStoredParams *params);
int ParamRecord_Equal(const FpgaStoredParams *a, const FpgaStoredParams *b);
int ParamRecord_SnapshotEqual(const ParamSnapshot *a, const ParamSnapshot *b);
int ParamRecord_Encode(const ParamSnapshot *snapshot, uint64_t sequence, uint8_t *record);
int ParamRecord_Decode(const uint8_t *record, ParamSnapshot *snapshot, uint64_t *sequence);
/* A complete envelope with an unsupported schema must block automatic writes. */
int ParamRecord_IsCommitted(const uint8_t *record);
/* Decode X's big-endian V3 FPGP/CALB/RSET, never Y's legacy format. */
int ParamRecord_DecodeLegacy(const uint8_t *record, uint32_t kind,
                             ParamSnapshot *snapshot, uint32_t *sequence);
#endif
