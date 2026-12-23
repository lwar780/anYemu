#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Read-only EROFS extractor for the rootless engine: unpacks EROFS
// apex_payload.img (ColorOS 17 / modern OEM GSIs) without loop mounts or root.
// Supports flat plain, flat inline, and z_erofs LZ4 compressed compact/legacy
// layouts (including ZERO_PADDING). Regular files, directories, and symlinks
// are extracted with mode preserved; non-root owners go into owners_path.
//
// Returns 1 if image is EROFS and extracted, 0 if not an EROFS image,
// or -1 on error (message in err).
int vine_erofs_is_image(const char *image);
int vine_erofs_extract(const char *image, const char *dest, const char *owners_path,
                       char *err, unsigned long err_len);

#ifdef __cplusplus
}
#endif
