#include "jpg.h"

#include <errno.h>
#include <fcntl.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

static gboolean
split_extension (const char *path,
                 const char **extension)
{
    if (path == NULL || path[0] == '\0')
        return FALSE;

    const char *basename = strrchr (path, '/');
    basename = basename != NULL ? basename + 1 : path;

    const char *dot = strrchr (basename, '.');
    if (dot == NULL || dot == basename || dot[1] == '\0')
        return FALSE;

    if (extension != NULL)
        *extension = dot + 1;

    return TRUE;
}

static gboolean
format_matches_extension (GdkPixbufFormat *format,
                          const char      *extension)
{
    if (gdk_pixbuf_format_is_disabled (format))
        return FALSE;

    g_auto(GStrv) extensions = gdk_pixbuf_format_get_extensions (format);
    for (guint i = 0; extensions[i] != NULL; i++)
    {
        if (g_ascii_strcasecmp (extensions[i], extension) == 0)
            return TRUE;
    }

    return FALSE;
}

static gboolean
jpeg_saver_available (void)
{
    gboolean available = FALSE;
    GSList *formats = gdk_pixbuf_get_formats ();

    for (GSList *l = formats; l != NULL && !available; l = l->next)
    {
        GdkPixbufFormat *format = l->data;
        if (gdk_pixbuf_format_is_disabled (format) ||
            !gdk_pixbuf_format_is_writable (format))
            continue;

        g_autofree char *name = gdk_pixbuf_format_get_name (format);
        if (g_strcmp0 (name, "jpeg") == 0)
            available = TRUE;
    }

    g_slist_free (formats);
    return available;
}

/* The returned format name is a GdkPixbuf format name, or NULL. */
static char *
format_for_path (const char *path)
{
    const char *extension = NULL;
    if (!split_extension (path, &extension))
        return NULL;

    char *format_name = NULL;
    GSList *formats = gdk_pixbuf_get_formats ();

    for (GSList *l = formats; l != NULL && format_name == NULL; l = l->next)
    {
        GdkPixbufFormat *format = l->data;

        if (format_matches_extension (format, extension))
            format_name = gdk_pixbuf_format_get_name (format);
    }

    g_slist_free (formats);
    return format_name;
}

gboolean
jpg_path_is_supported (const char *path)
{
    g_return_val_if_fail (path != NULL, FALSE);

    g_autofree char *format = format_for_path (path);
    if (format == NULL || g_strcmp0 (format, "jpeg") == 0)
        return FALSE;

    return jpeg_saver_available ();
}

char *
jpg_get_output_path (const char *path,
                     guint64     index)
{
    g_return_val_if_fail (path != NULL, NULL);

    if (!split_extension (path, NULL))
        return NULL;

    const char *basename = strrchr (path, '/');
    basename = basename != NULL ? basename + 1 : path;
    const char *dot = strrchr (basename, '.');

    g_autofree char *directory = g_strndup (path, (gsize) (basename - path));
    g_autofree char *stem = g_strndup (basename, (gsize) (dot - basename));
    g_autofree char *suffix = index == 0
                                  ? g_strdup ("")
                                  : g_strdup_printf ("-%" G_GUINT64_FORMAT, index);

    return g_strconcat (directory, stem, suffix, ".jpg", NULL);
}

static char *
create_temp_file (const char  *source_path,
                  GError     **error)
{
    g_autofree char *directory = g_path_get_dirname (source_path);
    g_autofree char *temp_path = g_strdup_printf ("%s/.image-jpg-XXXXXX", directory);

    int fd = g_mkstemp (temp_path);
    if (fd < 0)
    {
        int saved_errno = errno;
        g_set_error (error,
                     G_IO_ERROR,
                     g_io_error_from_errno (saved_errno),
                     "Could not create temporary file: %s",
                     g_strerror (saved_errno));
        return NULL;
    }

    g_close (fd, NULL);
    return g_steal_pointer (&temp_path);
}

/* Composite RGBA pixels over an opaque white background for JPEG output. */
static GdkPixbuf *
flatten_alpha_on_white (GdkPixbuf *pixbuf)
{
    int width = gdk_pixbuf_get_width (pixbuf);
    int height = gdk_pixbuf_get_height (pixbuf);

    GdkPixbuf *flattened = gdk_pixbuf_new (GDK_COLORSPACE_RGB,
                                           FALSE,
                                           8,
                                           width,
                                           height);
    if (flattened == NULL)
        return NULL;

    const guchar *source_pixels = gdk_pixbuf_read_pixels (pixbuf);
    int source_stride = gdk_pixbuf_get_rowstride (pixbuf);
    guchar *target_pixels = gdk_pixbuf_get_pixels (flattened);
    int target_stride = gdk_pixbuf_get_rowstride (flattened);

    for (int y = 0; y < height; y++)
    {
        const guchar *source_row = source_pixels + y * source_stride;
        guchar *target_row = target_pixels + y * target_stride;

        for (int x = 0; x < width; x++)
        {
            const guchar *source = source_row + x * 4;
            guchar *target = target_row + x * 3;
            guint alpha = source[3];

            if (alpha == 255)
            {
                target[0] = source[0];
                target[1] = source[1];
                target[2] = source[2];
            }
            else if (alpha == 0)
            {
                target[0] = 255;
                target[1] = 255;
                target[2] = 255;
            }
            else
            {
                guint inverse = 255 - alpha;
                target[0] = (guchar) ((source[0] * alpha + 255 * inverse + 127) / 255);
                target[1] = (guchar) ((source[1] * alpha + 255 * inverse + 127) / 255);
                target[2] = (guchar) ((source[2] * alpha + 255 * inverse + 127) / 255);
            }
        }
    }

    return flattened;
}

/* Publish the completed temp file under the first free output name without
 * replacing anything that already exists. */
static char *
publish_output (const char  *temp_path,
                const char  *source_path,
                GError     **error)
{
    for (guint64 index = 0; ; index++)
    {
        g_autofree char *candidate = jpg_get_output_path (source_path, index);
        if (candidate == NULL)
        {
            g_set_error_literal (error,
                                 G_IO_ERROR,
                                 G_IO_ERROR_NOT_SUPPORTED,
                                 "Image filename has no extension");
            return NULL;
        }

        if (link (temp_path, candidate) == 0)
        {
            g_unlink (temp_path);
            return g_steal_pointer (&candidate);
        }

        int saved_errno = errno;
        if (saved_errno == EEXIST)
            continue;

        /* Filesystems without hard links: reserve the name exclusively and
         * rename the completed temp file over our own placeholder. */
        if (saved_errno == EPERM || saved_errno == EOPNOTSUPP ||
            saved_errno == EXDEV || saved_errno == ENOSYS ||
            saved_errno == EMLINK)
        {
            int fd = g_open (candidate, O_WRONLY | O_CREAT | O_EXCL, 0600);
            if (fd < 0)
            {
                int open_errno = errno;
                if (open_errno == EEXIST)
                    continue;

                g_set_error (error,
                             G_IO_ERROR,
                             g_io_error_from_errno (open_errno),
                             "Could not write output file: %s",
                             g_strerror (open_errno));
                return NULL;
            }
            g_close (fd, NULL);

            if (g_rename (temp_path, candidate) != 0)
            {
                int rename_errno = errno;
                g_unlink (candidate);
                g_set_error (error,
                             G_IO_ERROR,
                             g_io_error_from_errno (rename_errno),
                             "Could not write output file: %s",
                             g_strerror (rename_errno));
                return NULL;
            }

            return g_steal_pointer (&candidate);
        }

        g_set_error (error,
                     G_IO_ERROR,
                     g_io_error_from_errno (saved_errno),
                     "Could not write output file: %s",
                     g_strerror (saved_errno));
        return NULL;
    }
}

char *
jpg_convert_file (const char  *path,
                  GError     **error)
{
    g_return_val_if_fail (path != NULL, NULL);
    g_return_val_if_fail (error == NULL || *error == NULL, NULL);

    g_autofree char *format = format_for_path (path);
    if (format == NULL || !jpeg_saver_available ())
    {
        g_set_error_literal (error,
                             G_IO_ERROR,
                             G_IO_ERROR_NOT_SUPPORTED,
                             "Unsupported image format");
        return NULL;
    }

    if (g_strcmp0 (format, "jpeg") == 0)
    {
        g_set_error_literal (error,
                             G_IO_ERROR,
                             G_IO_ERROR_NOT_SUPPORTED,
                             "Image is already a JPEG");
        return NULL;
    }

    GError *local_error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file (path, &local_error);
    if (pixbuf == NULL)
    {
        g_propagate_prefixed_error (error, local_error, "Could not read image: ");
        return NULL;
    }

    /* A file with a supported non-JPEG extension can still contain JPEG data. */
    GdkPixbufFormat *actual_format = gdk_pixbuf_get_file_info (path, NULL, NULL);
    if (actual_format != NULL)
    {
        g_autofree char *actual_name = gdk_pixbuf_format_get_name (actual_format);
        if (g_strcmp0 (actual_name, "jpeg") == 0)
        {
            g_object_unref (pixbuf);
            g_set_error_literal (error,
                                 G_IO_ERROR,
                                 G_IO_ERROR_NOT_SUPPORTED,
                                 "Image is already a JPEG");
            return NULL;
        }
    }

    /* Bake EXIF/TIFF orientation into pixels before dropping metadata. */
    GdkPixbuf *oriented = gdk_pixbuf_apply_embedded_orientation (pixbuf);
    if (oriented != NULL)
    {
        g_object_unref (pixbuf);
        pixbuf = oriented;
    }

    if (gdk_pixbuf_get_colorspace (pixbuf) != GDK_COLORSPACE_RGB ||
        gdk_pixbuf_get_bits_per_sample (pixbuf) != 8)
    {
        g_object_unref (pixbuf);
        g_set_error_literal (error,
                             G_IO_ERROR,
                             G_IO_ERROR_NOT_SUPPORTED,
                             "Unsupported image pixel format");
        return NULL;
    }

    GdkPixbuf *output = pixbuf;
    if (gdk_pixbuf_get_has_alpha (pixbuf))
    {
        output = flatten_alpha_on_white (pixbuf);
        if (output == NULL)
        {
            g_object_unref (pixbuf);
            g_set_error_literal (error,
                                 G_IO_ERROR,
                                 G_IO_ERROR_NO_SPACE,
                                 "Could not allocate JPEG image");
            return NULL;
        }
        g_object_unref (pixbuf);
    }

    g_autofree char *temp_path = create_temp_file (path, &local_error);
    if (temp_path == NULL)
    {
        g_object_unref (output);
        g_propagate_error (error, local_error);
        return NULL;
    }

    gboolean saved = gdk_pixbuf_save (output, temp_path, "jpeg", &local_error,
                                      "quality", "92", NULL);
    g_object_unref (output);

    if (!saved)
    {
        g_propagate_prefixed_error (error, local_error, "Could not encode image: ");
        g_unlink (temp_path);
        return NULL;
    }

    /* Match the source file's mode; fall back to a normal readable mode. */
    GStatBuf stat_buf;
    mode_t mode = 0644;
    if (g_stat (path, &stat_buf) == 0)
        mode = stat_buf.st_mode & 0777;

    if (g_chmod (temp_path, mode) != 0)
    {
        int saved_errno = errno;
        g_set_error (error,
                     G_IO_ERROR,
                     g_io_error_from_errno (saved_errno),
                     "Could not set output permissions: %s",
                     g_strerror (saved_errno));
        g_unlink (temp_path);
        return NULL;
    }

    g_autofree char *output_path = publish_output (temp_path, path, &local_error);
    if (output_path == NULL)
    {
        g_unlink (temp_path);
        g_propagate_error (error, local_error);
        return NULL;
    }

    return g_steal_pointer (&output_path);
}
