// Read-only EROFS extractor, see erofs_extract.h.
// Compile standalone to test against a real apex_payload.img:
//   gcc -std=c11 -O2 -Wall -Wextra -DVINE_EROFS_EXTRACT_MAIN erofs_extract.c -o /tmp/erofs_extract

#include "erofs_extract.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define EROFS_SUPER_MAGIC_V1 0xE0F5E1E2U
#define EROFS_SUPER_OFFSET   1024U

#define EROFS_INODE_FLAT_PLAIN          0
#define EROFS_INODE_FLAT_COMPRESSION_L  1
#define EROFS_INODE_FLAT_INLINE         2
#define EROFS_INODE_FLAT_COMPRESSION_C  3

#define Z_EROFS_ADVISE_COMPACTED_2B     0x0001
#define Z_EROFS_ADVISE_BIG_PCLUSTER_1   0x0002
#define Z_EROFS_ADVISE_BIG_PCLUSTER_2   0x0004
#define Z_EROFS_COMPRESSION_LZ4         0

#define Z_EROFS_LCLUSTER_TYPE_PLAIN     0
#define Z_EROFS_LCLUSTER_TYPE_HEAD1     1
#define Z_EROFS_LCLUSTER_TYPE_NONHEAD   2
#define Z_EROFS_LCLUSTER_TYPE_HEAD2     3
#define Z_EROFS_LCLUSTER_TYPE_MASK      3

#define EROFS_FEATURE_INCOMPAT_ZERO_PADDING 0x0001

#define EROFS_DT_DIR     2
#define EROFS_DT_SYMLINK 7

#define EROFS_MAX_DEPTH  64

typedef struct {
    int fd;
    uint64_t img_size;
    uint32_t blksz;
    uint32_t blkszbits;
    uint32_t meta_blkaddr;
    uint32_t f_incompat;
    uint16_t root_nid;
    const char *dest;
    FILE *owners;
    char *err;
    unsigned long err_len;
    int failed;
    uint64_t seen[4096];
    size_t seen_count;
} erofs_ctx;

typedef struct {
    uint32_t ver;
    uint32_t layout;
    uint32_t xattr_icount;
    uint32_t mode;
    uint64_t size;
    uint32_t u_raw;
    uint32_t uid;
    uint32_t gid;
    uint32_t hdr_size;
    uint64_t off;
} erofs_inode;

typedef struct {
    uint64_t la;
    uint64_t pa;
    uint64_t llen;
    uint64_t plen;
    uint32_t type;
    uint32_t delta0;
    uint32_t blkaddr;
    int compressed;
    int partial;
} z_erofs_extent;

static uint16_t rd16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}
static uint32_t rd32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64(const uint8_t *p) {
    return (uint64_t)rd32(p) | ((uint64_t)rd32(p + 4) << 32);
}

static void fail(erofs_ctx *c, const char *fmt, ...) {
    if (c->failed) return;
    c->failed = 1;
    if (!c->err || c->err_len == 0) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(c->err, c->err_len, fmt, ap);
    va_end(ap);
}

static int pread_all(int fd, void *buf, size_t n, uint64_t off) {
    uint8_t *p = (uint8_t *)buf;
    size_t got = 0;
    while (got < n) {
        ssize_t r = pread(fd, p + got, n - got, (off_t)(off + got));
        if (r < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        if (r == 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static int read_at(erofs_ctx *c, uint64_t off, void *buf, size_t n) {
    if (off + n > c->img_size || off + n < off) {
        fail(c, "erofs read out of bounds (off=%llu len=%zu size=%llu)",
             (unsigned long long)off, n, (unsigned long long)c->img_size);
        return -1;
    }
    if (pread_all(c->fd, buf, n, off) != 0) {
        fail(c, "erofs pread failed at %llu: %s", (unsigned long long)off, strerror(errno));
        return -1;
    }
    return 0;
}

// Raw LZ4 block decoder (safe bounds-checked).
static int lz4_decompress_safe(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    size_t sp = 0, dp = 0;
    while (sp < src_len) {
        uint8_t token = src[sp++];
        size_t lit_len = token >> 4;
        if (lit_len == 15) {
            uint8_t b;
            do {
                if (sp >= src_len) return -1;
                b = src[sp++];
                lit_len += b;
            } while (b == 255);
        }
        if (lit_len > src_len - sp || lit_len > dst_cap - dp) return -1;
        if (lit_len) {
            memcpy(dst + dp, src + sp, lit_len);
            sp += lit_len;
            dp += lit_len;
        }
        if (sp >= src_len) break;
        if (src_len - sp < 2) return -1;
        uint32_t offset = (uint32_t)src[sp] | ((uint32_t)src[sp + 1] << 8);
        sp += 2;
        if (offset == 0 || offset > dp) return -1;
        size_t match_len = (token & 0x0F) + 4;
        if ((token & 0x0F) == 15) {
            uint8_t b;
            do {
                if (sp >= src_len) return -1;
                b = src[sp++];
                match_len += b;
            } while (b == 255);
        }
        if (match_len > dst_cap - dp) return -1;
        while (match_len--) {
            dst[dp] = dst[dp - offset];
            dp++;
        }
    }
    return (int)dp;
}

static uint32_t xattr_ibody_size(uint32_t xattr_icount) {
    if (xattr_icount == 0) return 0;
    return 12U + (xattr_icount - 1U) * 4U;
}

static int read_inode(erofs_ctx *c, uint64_t nid, erofs_inode *out) {
    uint64_t off = (uint64_t)c->meta_blkaddr * c->blksz + nid * 32ULL;
    uint8_t buf[64];
    if (read_at(c, off, buf, 32) != 0) return -1;
    uint16_t fmt = rd16(buf);
    out->ver = fmt & 1U;
    out->layout = (fmt >> 1) & 7U;
    out->xattr_icount = rd16(buf + 2);
    out->mode = rd16(buf + 4);
    out->off = off;
    if (out->ver == 0) {
        out->hdr_size = 32;
        out->size = rd32(buf + 8);
        out->u_raw = rd32(buf + 16);
        out->uid = rd16(buf + 24);
        out->gid = rd16(buf + 26);
    } else {
        if (read_at(c, off + 32, buf + 32, 32) != 0) return -1;
        out->hdr_size = 64;
        out->size = rd64(buf + 8);
        out->u_raw = rd32(buf + 16);
        out->uid = rd32(buf + 24);
        out->gid = rd32(buf + 28);
    }
    return 0;
}

static int read_flat_range(erofs_ctx *c, const erofs_inode *ino, uint64_t pos, uint8_t *dst, size_t n) {
    if (ino->layout == EROFS_INODE_FLAT_PLAIN) {
        uint64_t off = (uint64_t)ino->u_raw * c->blksz + pos;
        return read_at(c, off, dst, n);
    }
    if (ino->layout == EROFS_INODE_FLAT_INLINE) {
        uint64_t full = (ino->size / c->blksz) * c->blksz;
        uint64_t done = 0;
        if (pos < full) {
            size_t chunk = (size_t)((pos + n <= full) ? n : (full - pos));
            uint64_t off = (uint64_t)ino->u_raw * c->blksz + pos;
            if (read_at(c, off, dst, chunk) != 0) return -1;
            done += chunk;
        }
        if (done < n) {
            uint64_t tail_off = ino->off + ino->hdr_size + xattr_ibody_size(ino->xattr_icount);
            uint64_t tpos = (pos + done) - full;
            size_t chunk = n - (size_t)done;
            if (read_at(c, tail_off + tpos, dst + done, chunk) != 0) return -1;
        }
        return 0;
    }
    fail(c, "unsupported flat layout %u", ino->layout);
    return -1;
}

// Decode a single legacy (8B) lcluster index entry.
static void decode_legacy_lcluster(const uint8_t *p, uint32_t *type, uint32_t *d0, uint32_t *blkaddr, uint32_t *clusterofs) {
    uint16_t advise = rd16(p);
    *type = advise & Z_EROFS_LCLUSTER_TYPE_MASK;
    uint16_t c_ofs = rd16(p + 2);
    *d0 = c_ofs;
    *clusterofs = c_ofs;
    *blkaddr = rd32(p + 4);
}

// Unpack a single compacted pack (4B packed with 2b or 4b per lcluster).
// Exact Linux fs/erofs/zmap.c compacted_2b / compacted_4b index decoder.
static uint32_t decode_compacted_entry(const uint8_t *pack, uint32_t idx, uint32_t encodebits) {
    uint32_t bits_pos = idx * encodebits;
    uint32_t byte_off = bits_pos >> 3;
    uint32_t bit_shift = bits_pos & 7U;
    uint32_t raw = (uint32_t)pack[byte_off] |
                   ((uint32_t)pack[byte_off + 1] << 8) |
                   ((uint32_t)pack[byte_off + 2] << 16);
    return (raw >> bit_shift) & ((1U << encodebits) - 1U);
}

static int z_erofs_compact_read(erofs_ctx *c, uint64_t base, uint64_t lcn, uint64_t total_lcn,
                                int lclusterbits, uint32_t *type_out, uint32_t *d0_out,
                                uint32_t *blkaddr_out, uint32_t *clusterofs_out,
                                int big_pcluster) {
        uint32_t lobits = (uint32_t)lclusterbits;
    uint32_t lomask = (1U << lobits) - 1U;
    uint32_t compacted_4b_initial = (32U - (uint32_t)(base & 31ULL)) / 4U;
    if (compacted_4b_initial == 8U) compacted_4b_initial = 0U;

    uint32_t e = (uint32_t)lcn;
    uint8_t pbuf[32];

    if (e < compacted_4b_initial) {
        // Initial partial compacted_4b pack: entries are 4B words starting at base,
        // wait: mkfs.erofs packs 2 entries per 8B block in compacted_4b_initial (lo16 + lo16 + startblk32).
        uint32_t pair = e / 2U;
        uint32_t lo_idx = e % 2U;
        if (read_at(c, base + (uint64_t)pair * 8ULL, pbuf, 8) != 0) return -1;
        uint32_t startblk = rd32(pbuf + 4);
        uint32_t head_count = 0, t = 0, v = 0;
        uint32_t cur_blk = startblk;
        uint32_t cblk_flag = 1U << (lobits - 1U);
        for (uint32_t i = 0; i <= lo_idx; i++) {
            uint32_t lo = rd16(pbuf + i * 2U);
            v = lo & lomask;
            t = (lo >> lobits) & 3U;
            if (big_pcluster) {
                if (i == lo_idx) { head_count = cur_blk - startblk; break; }
                if (t == Z_EROFS_LCLUSTER_TYPE_NONHEAD && (v & cblk_flag)) {
                    cur_blk += (v & (cblk_flag - 1U));
                }
            } else {
                if (t != Z_EROFS_LCLUSTER_TYPE_NONHEAD) head_count++;
            }
        }
        *type_out = t;
        *d0_out = v;
        *clusterofs_out = v;
        *blkaddr_out = startblk + head_count;
        return 0;
    }

    uint32_t rem = e - compacted_4b_initial;
    uint64_t p2 = base + (uint64_t)compacted_4b_initial * 4ULL;
    uint32_t total_2b_packs = (total_lcn > compacted_4b_initial)
        ? (uint32_t)((total_lcn - compacted_4b_initial) / 16U) : 0U;
    uint32_t p2_idx = rem / 16U;

    if (p2_idx < total_2b_packs) {
        // Standard 32B compacted_2b pack: 16 * (lobits+2) bits + 4B startblk at +28.
        uint32_t lo_idx = rem % 16U;
        uint32_t encodebits = lobits + 2U;
        memset(pbuf, 0, sizeof pbuf);
        if (read_at(c, p2 + (uint64_t)p2_idx * 32ULL, pbuf, 32) != 0) return -1;
        uint32_t startblk = rd32(pbuf + 28);
        uint32_t head_count = 0, t = 0, v = 0;
        uint32_t cur_blk = startblk;
        uint32_t cblk_flag = 1U << (lobits - 1U);
        for (uint32_t i = 0; i <= lo_idx; i++) {
            uint32_t entry = decode_compacted_entry(pbuf, i, encodebits);
            v = entry & lomask;
            t = (entry >> lobits) & 3U;
            if (big_pcluster) {
                if (i == lo_idx) { head_count = cur_blk - startblk; break; }
                if (t == Z_EROFS_LCLUSTER_TYPE_NONHEAD && (v & cblk_flag)) {
                    cur_blk += (v & (cblk_flag - 1U));
                }
            } else {
                if (t != Z_EROFS_LCLUSTER_TYPE_NONHEAD) head_count++;
            }
        }
        *type_out = t;
        *d0_out = v;
        *clusterofs_out = v;
        *blkaddr_out = startblk + head_count;
        return 0;
    }

    // Trailing compacted_4b pack: 2 entries per 8B (lo16 + lo16 + startblk32).
    uint32_t tail_rem = rem - total_2b_packs * 16U;
    uint32_t tail_pair = tail_rem / 2U;
    uint32_t lo_idx = tail_rem % 2U;
    uint64_t toff = p2 + (uint64_t)total_2b_packs * 32ULL + (uint64_t)tail_pair * 8ULL;
    if (read_at(c, toff, pbuf, 8) != 0) return -1;
    uint32_t startblk = rd32(pbuf + 4);
    uint32_t head_count = 0, t = 0, v = 0;
    uint32_t cur_blk = startblk;
    uint32_t cblk_flag = 1U << (lobits - 1U);
    for (uint32_t i = 0; i <= lo_idx; i++) {
        uint32_t lo = rd16(pbuf + i * 2U);
        v = lo & lomask;
        t = (lo >> lobits) & 3U;
        if (big_pcluster) {
            if (i == lo_idx) { head_count = cur_blk - startblk; break; }
            if (t == Z_EROFS_LCLUSTER_TYPE_NONHEAD && (v & cblk_flag)) {
                cur_blk += (v & (cblk_flag - 1U));
            }
        } else {
            if (t != Z_EROFS_LCLUSTER_TYPE_NONHEAD) head_count++;
        }
    }
    *type_out = t;
    *d0_out = v;
    *clusterofs_out = v;
    *blkaddr_out = startblk + head_count;
    return 0;
}

static int read_z_file(erofs_ctx *c, const erofs_inode *ino, uint8_t *out) {
    uint64_t mh_off = (ino->off + ino->hdr_size + xattr_ibody_size(ino->xattr_icount) + 7ULL) & ~7ULL;
    uint8_t mh[8];
    if (read_at(c, mh_off, mh, 8) != 0) return -1;
    uint16_t h_advise = rd16(mh + 4);
    uint16_t h_alg = rd16(mh + 6);
    uint32_t alg0 = h_alg & 0x0FU;
    if (alg0 != Z_EROFS_COMPRESSION_LZ4) {
        fail(c, "unsupported z_erofs compression algorithm %u", alg0);
        return -1;
    }
    int lclusterbits = (int)c->blkszbits + (int)(mh[0] & 7U); // h_clusterbits
    int big_pcluster = (h_advise & (Z_EROFS_ADVISE_BIG_PCLUSTER_1 | Z_EROFS_ADVISE_BIG_PCLUSTER_2)) != 0;
    int compacted_2b = (ino->layout == EROFS_INODE_FLAT_COMPRESSION_C) &&
                       ((h_advise & Z_EROFS_ADVISE_COMPACTED_2B) != 0);
    uint32_t lclustersize = 1U << lclusterbits;
    uint64_t total_lcn = (ino->size + lclustersize - 1ULL) / lclustersize;
    uint64_t idx_base = mh_off + 8ULL;

    // Cache pcluster decompression so consecutive lclusters reuse the buffer.
    uint32_t cached_blk = UINT32_MAX;
    uint8_t *comp_buf = (uint8_t *)malloc(c->blksz * 2U);
    uint8_t *decomp_buf = (uint8_t *)malloc(lclustersize * 1024U);
    if (!comp_buf || !decomp_buf) {
        free(comp_buf);
        free(decomp_buf);
        fail(c, "oom in z_erofs reader");
        return -1;
    }
    size_t cached_len = 0;

    uint64_t pos = 0;
    while (pos < ino->size) {
        uint64_t lcn = pos >> lclusterbits;
        uint32_t type = 0, d0 = 0, blkaddr = 0, clusterofs = 0;
        int rc = 0;
        if (ino->layout == EROFS_INODE_FLAT_COMPRESSION_L) {
            uint8_t ebuf[8];
            if (read_at(c, idx_base + lcn * 8ULL, ebuf, 8) != 0) { rc = -1; }
            else decode_legacy_lcluster(ebuf, &type, &d0, &blkaddr, &clusterofs);
        } else if (compacted_2b) {
            rc = z_erofs_compact_read(c, idx_base, lcn, total_lcn, lclusterbits,
                                      &type, &d0, &blkaddr, &clusterofs, big_pcluster);
        } else {
            uint8_t ebuf[8];
            if (read_at(c, idx_base + lcn * 8ULL, ebuf, 8) != 0) { rc = -1; }
            else decode_legacy_lcluster(ebuf, &type, &d0, &blkaddr, &clusterofs);
        }
        if (rc != 0) {
            free(comp_buf);
            free(decomp_buf);
            return -1;
        }

        // Walk back to head lcluster if non-head.
        uint64_t head_lcn = lcn;
        uint32_t h_type = type, h_d0 = d0, h_blk = blkaddr, h_ofs = clusterofs;
        int steps = 0;
        while (h_type == Z_EROFS_LCLUSTER_TYPE_NONHEAD && steps < 1024) {
            uint32_t cblk_flag_bw = 1U << (lclusterbits - 1U);
            uint32_t back = (big_pcluster && (h_d0 & cblk_flag_bw)) ? 1U : (h_d0 & 0x7FFFU);
            // In big_pcluster, the NONHEAD at (HEAD + 1) stores cblkcnt, not delta0.
            // If stepping back by `back` lands on another NONHEAD or step==0 with big_pcluster,
            // fall back cleanly to stepping back by 1.
            if (back == 0) back = 1;
            if (big_pcluster && steps == 0 && head_lcn > 0) {
                uint64_t prev = head_lcn - 1ULL;
                uint32_t pt = 0, pd = 0, pb = 0, po = 0;
                int prc = (ino->layout == EROFS_INODE_FLAT_COMPRESSION_L || !compacted_2b)
                    ? 0
                    : z_erofs_compact_read(c, idx_base, prev, total_lcn, lclusterbits,
                                           &pt, &pd, &pb, &po, big_pcluster);
                if (prc == 0 && pt != Z_EROFS_LCLUSTER_TYPE_NONHEAD) {
                    back = 1;
                }
            }
            if (back > head_lcn) break;
            head_lcn -= back;
            if (ino->layout == EROFS_INODE_FLAT_COMPRESSION_L || !compacted_2b) {
                uint8_t ebuf[8];
                if (read_at(c, idx_base + head_lcn * 8ULL, ebuf, 8) != 0) { rc = -1; break; }
                decode_legacy_lcluster(ebuf, &h_type, &h_d0, &h_blk, &h_ofs);
            } else {
                rc = z_erofs_compact_read(c, idx_base, head_lcn, total_lcn, lclusterbits,
                                          &h_type, &h_d0, &h_blk, &h_ofs, big_pcluster);
                if (rc != 0) break;
            }
            steps++;
        }
        if (rc != 0) {
            free(comp_buf);
            free(decomp_buf);
            return -1;
        }

        // Extent starts at logical offset (head_lcn * lclustersize + h_ofs).
        uint64_t ext_la = (head_lcn << lclusterbits) + h_ofs;
        uint64_t rel = (pos >= ext_la) ? (pos - ext_la) : 0;
        if (h_type == Z_EROFS_LCLUSTER_TYPE_PLAIN) {
            size_t chunk = (size_t)((pos + c->blksz <= ino->size) ? c->blksz : (ino->size - pos));
            uint64_t poff = (uint64_t)(h_blk + (rel / c->blksz)) * c->blksz + (rel & (c->blksz - 1U));
            if (read_at(c, poff, out + pos, chunk) != 0) {
                free(comp_buf);
                free(decomp_buf);
                return -1;
            }
            pos += chunk;
            continue;
        }

        if (h_blk != cached_blk) {
            uint32_t max_pblk = big_pcluster ? 64U : 1U;
            // Read cblkcnt from next NONHEAD cluster when big_pcluster is set.
            uint32_t pblk_cnt = 1U;
            if (big_pcluster && (head_lcn + 1ULL) < total_lcn) {
                uint32_t nt = 0, nd0 = 0, nblk = 0, nofs = 0;
                int nrc = (ino->layout == EROFS_INODE_FLAT_COMPRESSION_L || !compacted_2b)
                    ? 0
                    : z_erofs_compact_read(c, idx_base, head_lcn + 1ULL, total_lcn, lclusterbits,
                                           &nt, &nd0, &nblk, &nofs, big_pcluster);
                uint32_t cblk_flag = 1U << (lclusterbits - 1U);
                uint32_t cnt_val = (nd0 & cblk_flag) ? (nd0 & (cblk_flag - 1U)) : 0U;
                if (nrc == 0 && nt == Z_EROFS_LCLUSTER_TYPE_NONHEAD && cnt_val >= 1U && cnt_val <= max_pblk) {
                    pblk_cnt = cnt_val;
                }
            }
            size_t avail_blks = (size_t)((c->img_size / c->blksz) - h_blk);
            if (pblk_cnt > avail_blks) pblk_cnt = (uint32_t)avail_blks;
            if (pblk_cnt == 0) pblk_cnt = 1U;

            // Ensure comp_buf fits pblk_cnt blocks.
            int dlen = -1;
            uint32_t try_cnt = pblk_cnt;
            for (int attempt = 0; attempt < 2; attempt++) {
                uint32_t read_blks = (attempt == 0) ? try_cnt : 1U;
                size_t raw_len = (size_t)read_blks * c->blksz;
                uint8_t *cb = (read_blks <= 2U) ? comp_buf : (uint8_t *)malloc(raw_len);
                if (!cb) break;
                if (read_at(c, (uint64_t)h_blk * c->blksz, cb, raw_len) != 0) {
                    if (cb != comp_buf) free(cb);
                    free(comp_buf);
                    free(decomp_buf);
                    return -1;
                }
                const uint8_t *src = cb;
                size_t slen = raw_len;
                if (c->f_incompat & EROFS_FEATURE_INCOMPAT_ZERO_PADDING) {
                    while (slen > 0 && *src == 0) { src++; slen--; }
                }
                dlen = lz4_decompress_safe(src, slen, decomp_buf, lclustersize * 1024U);
                if (cb != comp_buf) free(cb);
                if (dlen > 0 || !big_pcluster || read_blks == 1U) break;
            }
            if (dlen <= 0 && big_pcluster && pblk_cnt >= 1U) {
                // In z_erofs BIG_PCLUSTER, extents that didn't compress are stored raw (uncompressed).
                size_t raw_len = (size_t)pblk_cnt * c->blksz;
                if (raw_len <= lclustersize * 1024U && read_at(c, (uint64_t)h_blk * c->blksz, decomp_buf, raw_len) == 0) {
                    dlen = (int)raw_len;
                }
            }
            if (dlen <= 0) {
                fail(c, "lz4 decompress failed at blk %u (pblk_cnt=%u type=%u lcn=%llu h_lcn=%llu)", h_blk, pblk_cnt, h_type, (unsigned long long)lcn, (unsigned long long)head_lcn);
                free(comp_buf);
                free(decomp_buf);
                return -1;
            }
            cached_blk = h_blk;
            cached_len = (size_t)dlen;
        }

        if (rel >= cached_len) {
            // If pos falls into the next extent after a partial cluster, advance to next lcluster boundary.
            uint64_t next_la = ((lcn + 1ULL) << lclusterbits);
            if (next_la <= pos || next_la > ino->size) {
                fail(c, "z_erofs extent underflow at pos=%llu rel=%llu len=%zu",
                     (unsigned long long)pos, (unsigned long long)rel, cached_len);
                free(comp_buf);
                free(decomp_buf);
                return -1;
            }
            pos = next_la;
            continue;
        }
        size_t avail = cached_len - (size_t)rel;
        size_t need = (size_t)(ino->size - pos);
        size_t take = (avail < need) ? avail : need;
        memcpy(out + pos, decomp_buf + rel, take);
        pos += take;
    }

    free(comp_buf);
    free(decomp_buf);
    return 0;
}

static int read_inode_data(erofs_ctx *c, const erofs_inode *ino, uint8_t *dst) {
    if (ino->size == 0) return 0;
    if (ino->layout == EROFS_INODE_FLAT_PLAIN || ino->layout == EROFS_INODE_FLAT_INLINE) {
        return read_flat_range(c, ino, 0, dst, (size_t)ino->size);
    }
    if (ino->layout == EROFS_INODE_FLAT_COMPRESSION_L || ino->layout == EROFS_INODE_FLAT_COMPRESSION_C) {
        return read_z_file(c, ino, dst);
    }
    fail(c, "unsupported erofs inode layout %u", ino->layout);
    return -1;
}

static void record_owner(erofs_ctx *c, const char *path, uint32_t uid, uint32_t gid, uint32_t mode) {
    if (!c->owners || (uid == 0 && gid == 0)) return;
    struct stat st;
    if (lstat(path, &st) != 0) return;
    fprintf(c->owners, "%llu %llu %u %u %o\n",
            (unsigned long long)st.st_dev, (unsigned long long)st.st_ino,
            uid, gid, mode & 07777U);
}

static int extract_node(erofs_ctx *c, uint64_t nid, const char *dst_path, int depth) {
    if (depth > EROFS_MAX_DEPTH) {
        fail(c, "erofs directory recursion limit exceeded");
        return -1;
    }
    erofs_inode ino;
    if (read_inode(c, nid, &ino) != 0) return -1;
    uint32_t ftype = ino.mode & 0170000U;

    if (ftype == S_IFDIR) {
        if (mkdir(dst_path, 0755) != 0 && errno != EEXIST) {
            fail(c, "mkdir %s: %s", dst_path, strerror(errno));
            return -1;
        }
        if (ino.size > 0) {
            uint8_t *data = (uint8_t *)malloc((size_t)ino.size);
            if (!data) { fail(c, "oom reading dir"); return -1; }
            if (read_inode_data(c, &ino, data) != 0) { free(data); return -1; }
            for (uint64_t boff = 0; boff < ino.size; boff += c->blksz) {
                uint64_t blen = (ino.size - boff < c->blksz) ? (ino.size - boff) : c->blksz;
                if (blen < 12) break;
                const uint8_t *blk = data + boff;
                uint16_t nameoff0 = rd16(blk + 8);
                uint32_t cnt = nameoff0 / 12U;
                for (uint32_t i = 0; i < cnt; i++) {
                    uint64_t cnid = rd64(blk + i * 12U);
                    uint16_t noff = rd16(blk + i * 12U + 8);
                    uint16_t nend = (i + 1U < cnt) ? rd16(blk + (i + 1U) * 12U + 8) : (uint16_t)blen;
                    if (noff >= blen || nend > blen || nend <= noff) continue;
                    size_t nlen = (size_t)(nend - noff);
                    while (nlen > 0 && blk[noff + nlen - 1] == '\0') nlen--;
                    if (nlen == 0 || nlen >= 256) continue;
                    char name[256];
                    memcpy(name, blk + noff, nlen);
                    name[nlen] = '\0';
                    if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0) continue;
                    char child[PATH_MAX];
                    int wl = snprintf(child, sizeof child, "%s/%s", dst_path, name);
                    if (wl <= 0 || (size_t)wl >= sizeof child) continue;
                    if (extract_node(c, cnid, child, depth + 1) != 0) {
                        free(data);
                        return -1;
                    }
                }
            }
            free(data);
        }
        chmod(dst_path, (ino.mode & 07777U) | 0700U);
        record_owner(c, dst_path, ino.uid, ino.gid, ino.mode);
        return 0;
    }

    if (ftype == S_IFLNK) {
        if (ino.size >= PATH_MAX) { fail(c, "symlink too long"); return -1; }
        char target[PATH_MAX];
        if (read_inode_data(c, &ino, (uint8_t *)target) != 0) return -1;
        target[ino.size] = '\0';
        unlink(dst_path);
        if (symlink(target, dst_path) != 0) {
            fail(c, "symlink %s -> %s: %s", dst_path, target, strerror(errno));
            return -1;
        }
        record_owner(c, dst_path, ino.uid, ino.gid, ino.mode);
        return 0;
    }

    if (ftype == S_IFREG) {
        int outfd = open(dst_path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (outfd < 0) {
            fail(c, "open %s: %s", dst_path, strerror(errno));
            return -1;
        }
        if (ino.size > 0) {
            uint8_t *buf = (uint8_t *)malloc((size_t)ino.size);
            if (!buf) { close(outfd); fail(c, "oom reading file"); return -1; }
            if (read_inode_data(c, &ino, buf) != 0) { free(buf); close(outfd); return -1; }
            size_t wrote = 0;
            while (wrote < (size_t)ino.size) {
                ssize_t w = write(outfd, buf + wrote, (size_t)ino.size - wrote);
                if (w < 0) {
                    if (errno == EINTR) continue;
                    fail(c, "write %s: %s", dst_path, strerror(errno));
                    free(buf);
                    close(outfd);
                    return -1;
                }
                wrote += (size_t)w;
            }
            free(buf);
        }
        close(outfd);
        chmod(dst_path, (ino.mode & 07777U) | 0600U);
        record_owner(c, dst_path, ino.uid, ino.gid, ino.mode);
        return 0;
    }

    // Skip device nodes, fifos, sockets (APEX images do not need them).
    return 0;
}

int vine_erofs_is_image(const char *image) {
    int fd = open(image, O_RDONLY);
    if (fd < 0) return 0;
    uint8_t magic_buf[4];
    int ok = (pread_all(fd, magic_buf, 4, EROFS_SUPER_OFFSET) == 0 &&
              rd32(magic_buf) == EROFS_SUPER_MAGIC_V1);
    close(fd);
    return ok;
}

int vine_erofs_extract(const char *image, const char *dest, const char *owners_path,
                       char *err, unsigned long err_len) {
    erofs_ctx c;
    memset(&c, 0, sizeof c);
    c.fd = -1;
    c.dest = dest;
    c.err = err;
    c.err_len = err_len;
    if (err && err_len) err[0] = '\0';

    c.fd = open(image, O_RDONLY);
    if (c.fd < 0) {
        fail(&c, "open %s: %s", image, strerror(errno));
        return -1;
    }
    struct stat st;
    if (fstat(c.fd, &st) != 0) {
        fail(&c, "fstat %s: %s", image, strerror(errno));
        close(c.fd);
        return -1;
    }
    c.img_size = (uint64_t)st.st_size;
    if (c.img_size < EROFS_SUPER_OFFSET + 128U) {
        close(c.fd);
        return 0;
    }
    uint8_t sb[128];
    if (read_at(&c, EROFS_SUPER_OFFSET, sb, sizeof sb) != 0) {
        close(c.fd);
        return -1;
    }
    if (rd32(sb) != EROFS_SUPER_MAGIC_V1) {
        close(c.fd);
        return 0;
    }
    c.blkszbits = sb[12];
    if (c.blkszbits < 9 || c.blkszbits > 16) {
        fail(&c, "invalid erofs blkszbits %u", c.blkszbits);
        close(c.fd);
        return -1;
    }
    c.blksz = 1U << c.blkszbits;
    c.root_nid = rd16(sb + 14);
    c.meta_blkaddr = rd32(sb + 40);
    c.f_incompat = rd32(sb + 80);

    if (owners_path && owners_path[0]) {
        c.owners = fopen(owners_path, "a");
    }
    int rc = extract_node(&c, c.root_nid, dest, 0);
    if (c.owners) fclose(c.owners);
    close(c.fd);
    return (rc == 0 && !c.failed) ? 1 : -1;
}

#ifdef VINE_EROFS_EXTRACT_MAIN
int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: %s <image> <dest> [owners]\n", argv[0]);
        return 2;
    }
    char err[512] = {0};
    const char *owners = argc > 3 ? argv[3] : NULL;
    int rc = vine_erofs_extract(argv[1], argv[2], owners, err, sizeof err);
    if (rc != 1) {
        fprintf(stderr, "erofs extract failed (rc=%d): %s\n", rc, err);
        return 1;
    }
    return 0;
}
#endif
