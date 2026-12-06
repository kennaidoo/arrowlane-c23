#ifndef ALN_H
#define ALN_H

#include <locale.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define ALN_NODISCARD [[nodiscard]]

static constexpr size_t ALN_PREFIX_BYTES = 38u;
static constexpr size_t ALN_MAX_HEADER_BYTES = 65'535u;
static constexpr size_t ALN_MAX_PAYLOAD_BYTES = 536'870'912u;
static constexpr size_t ALN_MAX_UNCOMPRESSED_BYTES = 1'073'741'824u;
static constexpr size_t ALN_MAX_SEGMENT_BYTES = 536'870'912u;
static constexpr uint32_t ALN_MAX_CHUNKS = 1'000'000u;
static constexpr uint32_t ALN_FORMAT_VERSION = 1u;
static constexpr uint32_t ALN_CRC32_POLYNOMIAL = 0xEDB8'8320u;

#define ALN_PRODUCER "arrowlane/0.4.0"

static_assert(ALN_PREFIX_BYTES == 38u, "the wire prefix is 38 bytes");
static_assert(sizeof(uint64_t) == 8u, "the wire format assumes 8 byte integers");
/* This language check is meaningful only in C. A C++ translation unit that
 * includes this header must compile, because the wire format is shared with C++
 * and Rust embedders. The other two asserts below are valid C++ and stay as they
 * are. */
#if !defined(__cplusplus)
static_assert(__STDC_VERSION__ == 202311L, "build as ISO C23 with -std=c23");
#endif

enum aln_status : uint8_t {
    ALN_OK = 0,
    ALN_ERR_INVALID,
    ALN_ERR_NOMEM,
    ALN_ERR_BUFFER_SMALL,
    ALN_ERR_BAD_MAGIC,
    ALN_ERR_BAD_VERSION,
    ALN_ERR_UNKNOWN_LANE,
    ALN_ERR_TRUNCATED,
    ALN_ERR_OVERSIZE,
    ALN_ERR_CHECKSUM,
    ALN_ERR_BAD_HEADER,
    ALN_ERR_SCHEMA,
    ALN_ERR_IPC,
    ALN_ERR_ZSTD,
    ALN_ERR_SHM,
    ALN_ERR_AUTH,
    ALN_ERR_UNSUPPORTED,
    ALN_ERR_IO
};

enum aln_lane : uint8_t {
    ALN_LANE_JSON = 1,
    ALN_LANE_IPC = 2,
    ALN_LANE_IPC_ZSTD = 3,
    ALN_LANE_SHM = 4
};

struct aln_buf {
    uint8_t *data;
    size_t len;
    size_t cap;
};

struct aln_frame {
    uint8_t lane;
    uint16_t flags;
    uint64_t rows;
    uint64_t payload_len;
    uint64_t uncompressed_len;
    uint32_t crc;
    uint16_t header_len;
    const uint8_t *header;
    const uint8_t *payload;
};

struct aln_header {
    const char *media_type;
    uint64_t ncols;
    const char *producer;
    const char *schema_b64;
    const char *codec;
    int zstd_level;
    const char *segment;
    bool has_chunk;
    const char *chunk_id;
    uint64_t chunk_index;
    bool chunk_last;
};

enum aln_json_kind : uint8_t {
    ALN_JSON_OBJECT,
    ALN_JSON_ARRAY,
    ALN_JSON_STRING,
    ALN_JSON_NUMBER,
    ALN_JSON_TRUE,
    ALN_JSON_FALSE,
    ALN_JSON_NULL,
    ALN_JSON_COLON,
    ALN_JSON_COMMA,
    ALN_JSON_END
};

struct aln_json {
    const char *p;
    const char *end;
    unsigned depth;
};

struct aln_header_reader {
    char media_type[64];
    char producer[64];
    char codec[16];
    char segment[64];
    const char *schema;
    size_t schema_len;
    uint64_t ncols;
    bool has_chunk;
    char chunk_id[33];
    uint64_t chunk_index;
    bool chunk_last;
};

enum aln_type : uint8_t {
    ALN_T_I64 = 1,
    ALN_T_F64,
    ALN_T_BOOL,
    ALN_T_UTF8,
    ALN_T_BINARY,
    ALN_T_DATE32,
    ALN_T_DEC128,
    ALN_T_TS_US
};

struct aln_column {
    const char *name;
    enum aln_type type;
    const uint8_t *validity;
    const void *values;
    const int32_t *offsets;
    const uint8_t *bytes;
    int32_t scale;
    const char *timezone;
};

struct aln_table {
    int64_t rows;
    int64_t ncols;
    const struct aln_column *cols;
};

struct aln_fixture {
    struct aln_table table;
    struct aln_column cols[8];
    void *blocks[24];
    size_t nblocks;
    int64_t rows;
};

#define ALN_MAX_FIELDS 64
#define ALN_MAX_NAME 64

struct aln_schema_field {
    char name[ALN_MAX_NAME];
    enum aln_type type;
    bool nullable;
    int32_t precision;
    int32_t scale;
    char timezone[ALN_MAX_NAME];
};

struct aln_schema {
    int64_t ncols;
    struct aln_schema_field *fields;
    struct aln_buf storage;
};

struct aln_owned_table {
    struct aln_table table;
    struct aln_column *cols;
    void *blocks[64];
    size_t nblocks;
};

struct aln_fb {
    const uint8_t *base;
    size_t len;
};

struct aln_fb_table {
    size_t pos;
    size_t vtable;
    uint16_t vtable_bytes;
    uint16_t table_bytes;
};

ALN_NODISCARD const char *aln_status_text(enum aln_status status);
ALN_NODISCARD uint32_t aln_crc32(const unsigned char *data, size_t len);
ALN_NODISCARD size_t aln_base64_encode(const unsigned char *input, size_t len, char *out,
                                       size_t cap);
ALN_NODISCARD size_t aln_base64_decode(const char *text, size_t len, unsigned char *out,
                                       size_t cap);
ALN_NODISCARD size_t aln_format_double(char *out, size_t cap, double value);
ALN_NODISCARD locale_t aln_c_locale(void);
ALN_NODISCARD size_t aln_json_string(char *out, size_t cap, const char *text, size_t len);
void aln_prefix_write(uint8_t *out, const struct aln_frame *frame);
ALN_NODISCARD enum aln_status aln_prefix_read(const uint8_t *wire, size_t len,
                                              struct aln_frame *out, size_t *header_offset);
ALN_NODISCARD size_t aln_header_write(char *out, size_t cap, const struct aln_header *header);
ALN_NODISCARD enum aln_status aln_json_next(struct aln_json *it, enum aln_json_kind *kind,
                                            const char **raw, size_t *len, double *number);
ALN_NODISCARD enum aln_status aln_json_skip(struct aln_json *it, unsigned max_depth);
ALN_NODISCARD enum aln_status aln_json_unescape(const char *raw, size_t len, char *out,
                                                size_t cap, size_t *out_len);
ALN_NODISCARD enum aln_status aln_header_read(const char *header, size_t len,
                                              struct aln_header_reader *out);
ALN_NODISCARD enum aln_status aln_frame_write(struct aln_buf *out, enum aln_lane lane,
                                              uint16_t flags, uint64_t rows, uint64_t ncols,
                                              uint64_t uncompressed_len, const uint8_t *payload,
                                              size_t payload_len, const char *schema_b64,
                                              const struct aln_header *header);
ALN_NODISCARD enum aln_status aln_frame_read(const uint8_t *wire, size_t len,
                                             struct aln_frame *out, size_t *header_offset);
ALN_NODISCARD uint32_t aln_column_digest(const struct aln_column *column, int64_t rows);
ALN_NODISCARD enum aln_status aln_fixture_build(int64_t rows, struct aln_fixture *out);
void aln_fixture_free(struct aln_fixture *fixture);
ALN_NODISCARD int32_t aln_days_from_civil(int year, unsigned month, unsigned day);
ALN_NODISCARD int64_t aln_micros_from_civil(int year, unsigned month, unsigned day,
                                            unsigned hour, unsigned minute, unsigned second);
ALN_NODISCARD uint16_t aln_month_start(unsigned leap, unsigned month);
ALN_NODISCARD unsigned aln_days_in_month(int year, unsigned month);
ALN_NODISCARD enum aln_status aln_json_encode(const struct aln_table *table,
                                              struct aln_buf *out);
ALN_NODISCARD uint64_t aln_pow10(unsigned power);
ALN_NODISCARD enum aln_status aln_schema_decode(const uint8_t *message, size_t len,
                                                struct aln_schema *out);
ALN_NODISCARD enum aln_status aln_schema_build_fixture(struct aln_schema *schema);
ALN_NODISCARD enum aln_status aln_schema_encode(const struct aln_schema *schema,
                                                struct aln_buf *out);
void aln_schema_free(struct aln_schema *schema);
ALN_NODISCARD enum aln_status aln_json_decode(const struct aln_schema *schema,
                                              const uint8_t *payload, size_t len,
                                              struct aln_owned_table *out);
void aln_owned_table_free(struct aln_owned_table *table);
ALN_NODISCARD enum aln_status aln_ipc_encode(const struct aln_table *table,
                                             const struct aln_schema *schema,
                                             struct aln_buf *out);
ALN_NODISCARD enum aln_status aln_ipc_decode(const uint8_t *wire, size_t len,
                                             struct aln_schema *schema,
                                             struct aln_owned_table *out);
ALN_NODISCARD enum aln_status aln_zstd_encode(const uint8_t *src, size_t len, int level,
                                              struct aln_buf *out);
ALN_NODISCARD enum aln_status aln_zstd_decode(const uint8_t *src, size_t len, size_t cap,
                                              struct aln_buf *out);
ALN_NODISCARD enum aln_status aln_pack(const struct aln_table *table, enum aln_lane lane,
                                       int level, struct aln_buf *out);

struct aln_shm_descriptor {
    char name[40];
    uint64_t length;
    uint32_t crc32;
    uint32_t offset;
    char token[64];
};

enum aln_topology : uint8_t {
    ALN_TOPO_SAME_HOST,
    ALN_TOPO_SAME_NETWORK,
    ALN_TOPO_WIDE_AREA
};

enum aln_policy : uint8_t {
    ALN_POLICY_LATENCY,
    ALN_POLICY_THROUGHPUT,
    ALN_POLICY_CPU
};

struct aln_score {
    const char *name;
    double value;
};

struct aln_reject {
    const char *name;
    const char *why;
};

struct aln_decision {
    enum aln_lane lane;
    const char *reason;
    double predicted_ms;
    uint64_t predicted_bytes;
    struct aln_score scores[4];
    size_t score_count;
    struct aln_reject rejected[4];
    size_t reject_count;
};

struct aln_chunk_reader {
    const uint8_t *wire;
    size_t len;
    size_t offset;
    uint64_t chunks;
    bool saw_last;
    char id[33];
    struct aln_frame frame;
};

ALN_NODISCARD enum aln_status aln_chunks_pack(const struct aln_table *table, enum aln_lane lane,
                                              uint32_t rows_per_chunk, struct aln_buf *out);
ALN_NODISCARD enum aln_status aln_chunks_open(const uint8_t *wire, size_t len,
                                              struct aln_chunk_reader *out);
ALN_NODISCARD enum aln_status aln_chunks_next(struct aln_chunk_reader *reader);

ALN_NODISCARD enum aln_status aln_shm_write(const uint8_t *data, size_t len, const char *token,
                                            struct aln_shm_descriptor *out);
ALN_NODISCARD enum aln_status aln_shm_read(const struct aln_shm_descriptor *descriptor,
                                           const char *token, struct aln_buf *out);
void aln_shm_discard(const struct aln_shm_descriptor *descriptor);
ALN_NODISCARD size_t aln_shm_sweep(double ttl_seconds);
ALN_NODISCARD enum aln_status aln_select(uint64_t rows, uint64_t arrow_bytes,
                                         enum aln_topology topology, enum aln_policy policy,
                                         const char *const *allowed, bool shm_ready,
                                         struct aln_decision *out);
ALN_NODISCARD double aln_predict_ms(enum aln_lane lane, uint64_t arrow_bytes,
                                    enum aln_topology topology, enum aln_policy policy);
ALN_NODISCARD uint32_t aln_costmodel_sha256_prefix(void);
ALN_NODISCARD bool aln_fb_table_at(const struct aln_fb *fb, size_t pos,
                                   struct aln_fb_table *out);
ALN_NODISCARD bool aln_fb_root(const struct aln_fb *fb, struct aln_fb_table *out);
ALN_NODISCARD bool aln_fb_field(const struct aln_fb *fb, const struct aln_fb_table *table,
                                uint16_t slot, size_t *out);
ALN_NODISCARD bool aln_fb_slot_present(const struct aln_fb *fb,
                                       const struct aln_fb_table *table, uint16_t slot);
ALN_NODISCARD bool aln_fb_target(const struct aln_fb *fb, const struct aln_fb_table *table,
                                 uint16_t slot, size_t *out);
ALN_NODISCARD bool aln_fb_u8_at(const struct aln_fb *fb, size_t at, uint8_t *out);
ALN_NODISCARD bool aln_fb_i16_at(const struct aln_fb *fb, size_t at, int16_t *out);
ALN_NODISCARD bool aln_fb_i32_at(const struct aln_fb *fb, size_t at, int32_t *out);
ALN_NODISCARD bool aln_fb_i64_at(const struct aln_fb *fb, size_t at, int64_t *out);
ALN_NODISCARD bool aln_fb_string(const struct aln_fb *fb, const struct aln_fb_table *table,
                                 uint16_t slot, const char **text, size_t *len);
ALN_NODISCARD bool aln_fb_vector(const struct aln_fb *fb, const struct aln_fb_table *table,
                                 uint16_t slot, uint32_t *count, size_t *data);
ALN_NODISCARD bool aln_fb_element(const struct aln_fb *fb, size_t data, uint32_t index,
                                  size_t *out);

ALN_NODISCARD enum aln_status aln_buf_reserve(struct aln_buf *buf, size_t extra);
ALN_NODISCARD enum aln_status aln_buf_append(struct aln_buf *buf, const void *src, size_t len);
ALN_NODISCARD enum aln_status aln_buf_append_zeros(struct aln_buf *buf, size_t len);
void aln_buf_free(struct aln_buf *buf);

#endif /* ALN_H */
