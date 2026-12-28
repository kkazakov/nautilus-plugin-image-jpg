#pragma once

#include <glib.h>

G_BEGIN_DECLS

/* TRUE when the filename extension maps to an enabled, readable GdkPixbuf
 * format other than JPEG and GdkPixbuf can write JPEG files. */
gboolean jpg_path_is_supported (const char *path);

/* Returns "<dirname>/<stem>.jpg" for index 0 and
 * "<dirname>/<stem>-<index>.jpg" for index > 0, or NULL when path has no
 * extension. */
char *jpg_get_output_path (const char *path,
                           guint64     index);

/* Writes the converted JPEG next to path using the first free name
 * <stem>.jpg, <stem>-1.jpg, <stem>-2.jpg, ... . The original is never
 * modified and existing files are never overwritten.
 * Returns the newly allocated output path, or NULL with error set. */
char *jpg_convert_file (const char *path,
                        GError    **error);

G_END_DECLS
