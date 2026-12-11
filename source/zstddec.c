// zstd's decoder (include/zstd: lib/common and lib/decompress of zstd 1.5.7,
// BSD license), built as one file. The pictures are packed with zstd
// (tools/zt3x.py); readahead.c unpacks them.
#define ZSTD_LEGACY_SUPPORT 0
#define ZSTD_DISABLE_ASM 1
#define DEBUGLEVEL 0
#define XXH_NAMESPACE ZSTD_

#include "zstd/common/debug.c"
#include "zstd/common/entropy_common.c"
#include "zstd/common/error_private.c"
#include "zstd/common/fse_decompress.c"
#include "zstd/common/xxhash.c"
#include "zstd/common/zstd_common.c"
#include "zstd/decompress/huf_decompress.c"
#include "zstd/decompress/zstd_ddict.c"
#include "zstd/decompress/zstd_decompress.c"
#include "zstd/decompress/zstd_decompress_block.c"
