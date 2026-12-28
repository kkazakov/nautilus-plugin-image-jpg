#include "jpg.h"

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

static char *
make_temp_dir (void)
{
    GError *error = NULL;
    char *dir = g_dir_make_tmp ("image-jpg-test-XXXXXX", &error);
    g_assert_no_error (error);
    return dir;
}

static void
remove_temp_dir (const char *dir)
{
    GDir *handle = g_dir_open (dir, 0, NULL);
    if (handle != NULL)
    {
        const char *name;
        while ((name = g_dir_read_name (handle)) != NULL)
        {
            g_autofree char *path = g_build_filename (dir, name, NULL);
            if (g_file_test (path, G_FILE_TEST_IS_DIR))
                g_rmdir (path);
            else
                g_unlink (path);
        }
        g_dir_close (handle);
    }
    g_rmdir (dir);
}

static guint
count_dir_entries (const char *dir)
{
    GDir *handle = g_dir_open (dir, 0, NULL);
    g_assert_nonnull (handle);

    guint count = 0;
    while (g_dir_read_name (handle) != NULL)
        count++;

    g_dir_close (handle);
    return count;
}

static void
assert_no_temp_files (const char *dir)
{
    GDir *handle = g_dir_open (dir, 0, NULL);
    g_assert_nonnull (handle);

    const char *name;
    while ((name = g_dir_read_name (handle)) != NULL)
        g_assert_false (g_str_has_prefix (name, ".image-jpg-"));

    g_dir_close (handle);
}

static void
write_bytes (const char  *path,
             const void  *data,
             gsize        length)
{
    GError *error = NULL;
    g_file_set_contents (path, data, (gssize) length, &error);
    g_assert_no_error (error);
}

static void
assert_file_equals (const char  *path,
                    const void  *data,
                    gsize        length)
{
    g_autofree char *contents = NULL;
    gsize contents_length = 0;
    g_assert_true (g_file_get_contents (path, &contents, &contents_length, NULL));
    g_assert_cmpuint (contents_length, ==, length);
    g_assert_cmpmem (contents, contents_length, data, length);
}

static GdkPixbuf *
make_quadrant_pixbuf (gboolean with_alpha)
{
    GdkPixbuf *pixbuf = gdk_pixbuf_new (GDK_COLORSPACE_RGB, with_alpha, 8, 32, 32);
    g_assert_nonnull (pixbuf);

    int stride = gdk_pixbuf_get_rowstride (pixbuf);
    guchar *pixels = gdk_pixbuf_get_pixels (pixbuf);
    int channels = gdk_pixbuf_get_n_channels (pixbuf);

    for (int y = 0; y < 32; y++)
    {
        for (int x = 0; x < 32; x++)
        {
            guchar *pixel = pixels + y * stride + x * channels;

            if (y < 16 && x < 16)
            {
                pixel[0] = 255; pixel[1] = 0; pixel[2] = 0;
            }
            else if (y < 16 && x >= 16)
            {
                pixel[0] = 0; pixel[1] = 255; pixel[2] = 0;
            }
            else if (y >= 16 && x < 16)
            {
                pixel[0] = 0; pixel[1] = 0; pixel[2] = 255;
            }
            else
            {
                pixel[0] = 255; pixel[1] = 255; pixel[2] = 255;
            }

            if (with_alpha)
                pixel[3] = 255;
        }
    }

    return pixbuf;
}

static GdkPixbuf *
make_alpha_band_pixbuf (void)
{
    GdkPixbuf *pixbuf = gdk_pixbuf_new (GDK_COLORSPACE_RGB, TRUE, 8, 32, 32);
    g_assert_nonnull (pixbuf);

    int stride = gdk_pixbuf_get_rowstride (pixbuf);
    guchar *pixels = gdk_pixbuf_get_pixels (pixbuf);

    for (int y = 0; y < 32; y++)
    {
        for (int x = 0; x < 32; x++)
        {
            guchar *pixel = pixels + y * stride + x * 4;

            if (x < 10)
            {
                /* Transparent red: must flatten to white. */
                pixel[0] = 255; pixel[1] = 0; pixel[2] = 0; pixel[3] = 0;
            }
            else if (x < 22)
            {
                /* Half-transparent black: must blend to mid gray. */
                pixel[0] = 0; pixel[1] = 0; pixel[2] = 0; pixel[3] = 128;
            }
            else
            {
                pixel[0] = 0; pixel[1] = 0; pixel[2] = 255; pixel[3] = 255;
            }
        }
    }

    return pixbuf;
}

static gboolean
save_fixture (GdkPixbuf  *pixbuf,
              const char *path,
              const char *format)
{
    GError *error = NULL;
    gboolean saved = gdk_pixbuf_save (pixbuf, path, format, &error, NULL);

    if (!saved)
        g_test_message ("could not create %s fixture: %s", format, error->message);

    g_clear_error (&error);
    return saved;
}

static GdkPixbuf *
load_pixbuf (const char *path)
{
    GError *error = NULL;
    GdkPixbuf *pixbuf = gdk_pixbuf_new_from_file (path, &error);
    if (pixbuf == NULL)
        g_test_message ("could not load %s: %s", path, error->message);
    g_assert_no_error (error);
    g_assert_nonnull (pixbuf);
    return pixbuf;
}

static gboolean
file_is_jpeg (const char *path)
{
    GdkPixbufFormat *format = gdk_pixbuf_get_file_info (path, NULL, NULL);
    if (format == NULL)
        return FALSE;

    g_autofree char *name = gdk_pixbuf_format_get_name (format);
    return g_strcmp0 (name, "jpeg") == 0;
}

static void
pixel_rgb (GdkPixbuf *pixbuf,
           int        x,
           int        y,
           guint     *red,
           guint     *green,
           guint     *blue)
{
    int channels = gdk_pixbuf_get_n_channels (pixbuf);
    const guchar *pixel = gdk_pixbuf_read_pixels (pixbuf) +
                          y * gdk_pixbuf_get_rowstride (pixbuf) +
                          x * channels;

    *red = pixel[0];
    *green = pixel[1];
    *blue = pixel[2];
}

static void
assert_color_approx (GdkPixbuf *pixbuf,
                     int        x,
                     int        y,
                     int        red,
                     int        green,
                     int        blue,
                     guint      tolerance)
{
    guint r, g, b;
    pixel_rgb (pixbuf, x, y, &r, &g, &b);

    g_assert_cmpuint ((guint) ABS ((int) r - red), <=, tolerance);
    g_assert_cmpuint ((guint) ABS ((int) g - green), <=, tolerance);
    g_assert_cmpuint ((guint) ABS ((int) b - blue), <=, tolerance);
}

static void
assert_failure (const char  *path,
                GIOErrorEnum expected_code,
                GError     **error)
{
    g_clear_error (error);
    g_autofree char *output = jpg_convert_file (path, error);
    g_assert_null (output);
    g_assert_nonnull (*error);
    g_assert_true (g_error_matches (*error, G_IO_ERROR, expected_code));
    g_clear_error (error);
}

static void
test_output_paths (void)
{
    static const struct
    {
        const char *input;
        guint64     index;
        const char *expected;
    } cases[] = {
        {"photo.png", 0, "photo.jpg"},
        {"photo.png", 1, "photo-1.jpg"},
        {"photo.png", 2, "photo-2.jpg"},
        {"photo.png", 12, "photo-12.jpg"},
        {"/a/b/photo.PNG", 0, "/a/b/photo.jpg"},
        {"/a/b/photo.PNG", 1, "/a/b/photo-1.jpg"},
        {"a.b.c.webp", 0, "a.b.c.jpg"},
        {".hidden.png", 0, ".hidden.jpg"},
        {".hidden.png", 1, ".hidden-1.jpg"},
        {"/dir/.hidden.webp", 0, "/dir/.hidden.jpg"},
        {"café 猫.tiff", 0, "café 猫.jpg"},
        {"trailing space .bmp", 0, "trailing space .jpg"},
        {"photo.jpg.png", 0, "photo.jpg.jpg"},
        {"photo.jpg.png", 1, "photo.jpg-1.jpg"},
    };

    for (guint i = 0; i < G_N_ELEMENTS (cases); i++)
    {
        g_autofree char *output = jpg_get_output_path (cases[i].input, cases[i].index);
        g_assert_cmpstr (output, ==, cases[i].expected);
    }

    static const char *invalid[] = {
        "", "photo", "photo.", ".hidden", "/dir/.hidden", "/", "dir/.",
    };
    for (guint i = 0; i < G_N_ELEMENTS (invalid); i++)
    {
        g_autofree char *output = jpg_get_output_path (invalid[i], 0);
        g_assert_null (output);
        g_assert_false (jpg_path_is_supported (invalid[i]));
    }

    g_assert_true (jpg_path_is_supported ("photo.png"));
    g_assert_true (jpg_path_is_supported ("/a/photo.PNG"));
    g_assert_true (jpg_path_is_supported ("/a/photo.bmp"));
    g_assert_false (jpg_path_is_supported ("photo.jpg"));
    g_assert_false (jpg_path_is_supported ("photo.JPG"));
    g_assert_false (jpg_path_is_supported ("photo.jpeg"));
    g_assert_false (jpg_path_is_supported ("photo.JPEG"));
    g_assert_false (jpg_path_is_supported ("photo.jpe"));
    g_assert_false (jpg_path_is_supported ("photo.txt"));
}

static void
test_formats (void)
{
    static const struct
    {
        const char *filename;
        const char *format;
    } formats[] = {
        {"image.png", "png"},
        {"image.webp", "webp"},
        {"image.bmp", "bmp"},
        {"image.tiff", "tiff"},
        {"image.ico", "ico"},
        {"image.avif", "avif"},
    };

    for (guint i = 0; i < G_N_ELEMENTS (formats); i++)
    {
        if (!jpg_path_is_supported (formats[i].filename))
        {
            g_test_message ("skipping unavailable format %s", formats[i].format);
            continue;
        }

        g_autofree char *dir = make_temp_dir ();
        g_autofree char *source_path = g_build_filename (dir, formats[i].filename, NULL);
        g_autofree char *expected_output = jpg_get_output_path (source_path, 0);

        GdkPixbuf *fixture = make_quadrant_pixbuf (TRUE);
        if (!save_fixture (fixture, source_path, formats[i].format))
        {
            g_object_unref (fixture);
            remove_temp_dir (dir);
            continue;
        }
        g_object_unref (fixture);

        g_autofree char *before = NULL;
        gsize before_length = 0;
        g_assert_true (g_file_get_contents (source_path, &before, &before_length, NULL));

        GError *error = NULL;
        g_autofree char *output_path = jpg_convert_file (source_path, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (output_path, ==, expected_output);
        g_assert_true (g_file_test (output_path, G_FILE_TEST_IS_REGULAR));
        g_assert_true (file_is_jpeg (output_path));

        g_autoptr(GdkPixbuf) result = load_pixbuf (output_path);
        g_assert_cmpint (gdk_pixbuf_get_width (result), ==, 32);
        g_assert_cmpint (gdk_pixbuf_get_height (result), ==, 32);
        g_assert_false (gdk_pixbuf_get_has_alpha (result));
        assert_color_approx (result, 8, 8, 255, 0, 0, 45);
        assert_color_approx (result, 24, 8, 0, 255, 0, 45);
        assert_color_approx (result, 8, 24, 0, 0, 255, 45);
        assert_color_approx (result, 24, 24, 255, 255, 255, 45);

        g_autofree char *after = NULL;
        gsize after_length = 0;
        g_assert_true (g_file_get_contents (source_path, &after, &after_length, NULL));
        g_assert_cmpuint (before_length, ==, after_length);
        g_assert_cmpmem (before, before_length, after, after_length);

        assert_no_temp_files (dir);
        g_assert_cmpuint (count_dir_entries (dir), ==, 2);
        remove_temp_dir (dir);
    }
}

static void
test_read_only_formats (void)
{
    g_autofree char *dir = make_temp_dir ();

    /* GIF has a GdkPixbuf loader but no writable GdkPixbuf saver. */
    if (jpg_path_is_supported ("pixel.gif"))
    {
        static const guint8 gif[] = {
            0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x01, 0x00, 0x01, 0x00,
            0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0x21,
            0xf9, 0x04, 0x01, 0x00, 0x00, 0x00, 0x00, 0x2c, 0x00, 0x00,
            0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x02, 0x02, 0x44,
            0x01, 0x00, 0x3b,
        };
        g_autofree char *gif_path = g_build_filename (dir, "pixel.gif", NULL);
        g_autofree char *expected = jpg_get_output_path (gif_path, 0);
        write_bytes (gif_path, gif, sizeof (gif));

        GError *error = NULL;
        g_autofree char *output_path = jpg_convert_file (gif_path, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (output_path, ==, expected);
        g_assert_true (file_is_jpeg (output_path));

        g_autoptr(GdkPixbuf) result = load_pixbuf (output_path);
        g_assert_cmpint (gdk_pixbuf_get_width (result), ==, 1);
        g_assert_cmpint (gdk_pixbuf_get_height (result), ==, 1);
    }
    else
    {
        g_test_message ("skipping GIF: no GdkPixbuf loader");
    }

    /* SVG is readable when an SVG GdkPixbuf loader is installed. */
    if (jpg_path_is_supported ("drawing.svg"))
    {
        static const char svg[] =
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"16\" height=\"8\">"
            "<rect width=\"16\" height=\"8\" fill=\"#ff0000\"/></svg>";
        g_autofree char *svg_path = g_build_filename (dir, "drawing.svg", NULL);
        g_autofree char *expected = jpg_get_output_path (svg_path, 0);
        write_bytes (svg_path, svg, sizeof (svg) - 1);

        GError *error = NULL;
        g_autofree char *output_path = jpg_convert_file (svg_path, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (output_path, ==, expected);
        g_assert_true (file_is_jpeg (output_path));

        g_autoptr(GdkPixbuf) result = load_pixbuf (output_path);
        g_assert_cmpint (gdk_pixbuf_get_width (result), ==, 16);
        g_assert_cmpint (gdk_pixbuf_get_height (result), ==, 8);
        assert_color_approx (result, 8, 4, 255, 0, 0, 45);
    }
    else
    {
        g_test_message ("skipping SVG: no GdkPixbuf loader");
    }

    assert_no_temp_files (dir);
    remove_temp_dir (dir);
}

static void
test_alpha_flattened_on_white (void)
{
    g_autofree char *dir = make_temp_dir ();
    g_autofree char *source_path = g_build_filename (dir, "alpha.png", NULL);
    g_autofree char *expected_output = jpg_get_output_path (source_path, 0);

    GdkPixbuf *fixture = make_alpha_band_pixbuf ();
    g_assert_true (save_fixture (fixture, source_path, "png"));
    g_object_unref (fixture);

    GError *error = NULL;
    g_autofree char *output_path = jpg_convert_file (source_path, &error);
    g_assert_no_error (error);
    g_assert_cmpstr (output_path, ==, expected_output);

    g_autoptr(GdkPixbuf) result = load_pixbuf (output_path);
    g_assert_false (gdk_pixbuf_get_has_alpha (result));
    g_assert_cmpint (gdk_pixbuf_get_width (result), ==, 32);
    g_assert_cmpint (gdk_pixbuf_get_height (result), ==, 32);

    /* Transparent red -> white background. */
    assert_color_approx (result, 4, 16, 255, 255, 255, 30);
    /* 50% black over white -> mid gray. */
    assert_color_approx (result, 16, 16, 127, 127, 127, 35);
    /* Opaque blue stays blue. */
    assert_color_approx (result, 27, 16, 0, 0, 255, 40);

    assert_no_temp_files (dir);
    remove_temp_dir (dir);
}

static void
test_collision_suffixes (void)
{
    g_autofree char *dir = make_temp_dir ();
    g_autofree char *source_path = g_build_filename (dir, "photo.png", NULL);

    GdkPixbuf *fixture = make_quadrant_pixbuf (FALSE);
    g_assert_true (save_fixture (fixture, source_path, "png"));
    g_object_unref (fixture);

    /* Repeated conversions fill <stem>.jpg, <stem>-1.jpg, ... <stem>-11.jpg. */
    for (guint i = 0; i < 12; i++)
    {
        g_autofree char *expected = jpg_get_output_path (source_path, i);
        GError *error = NULL;
        g_autofree char *output_path = jpg_convert_file (source_path, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (output_path, ==, expected);
        g_assert_true (g_file_test (output_path, G_FILE_TEST_IS_REGULAR));
        g_assert_true (file_is_jpeg (output_path));
    }

    assert_no_temp_files (dir);
    g_assert_cmpuint (count_dir_entries (dir), ==, 13);
    remove_temp_dir (dir);

    /* The first free suffix is used and existing files are never touched. */
    g_autofree char *gap_dir = make_temp_dir ();
    g_autofree char *gap_source = g_build_filename (gap_dir, "gap.png", NULL);
    g_autofree char *base_target = g_build_filename (gap_dir, "gap.jpg", NULL);
    g_autofree char *second_target = g_build_filename (gap_dir, "gap-2.jpg", NULL);

    GdkPixbuf *gap_fixture = make_quadrant_pixbuf (FALSE);
    g_assert_true (save_fixture (gap_fixture, gap_source, "png"));
    g_object_unref (gap_fixture);

    static const char sentinel_one[] = "occupied-base";
    static const char sentinel_two[] = "occupied-two";
    write_bytes (base_target, sentinel_one, sizeof (sentinel_one) - 1);
    write_bytes (second_target, sentinel_two, sizeof (sentinel_two) - 1);

    {
        g_autofree char *expected = jpg_get_output_path (gap_source, 1);
        g_autofree char *expected_path = g_build_filename (gap_dir, "gap-1.jpg", NULL);
        GError *error = NULL;
        g_autofree char *output_path = jpg_convert_file (gap_source, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (output_path, ==, expected);
        g_assert_cmpstr (output_path, ==, expected_path);
        g_assert_true (file_is_jpeg (output_path));
    }

    assert_file_equals (base_target, sentinel_one, sizeof (sentinel_one) - 1);
    assert_file_equals (second_target, sentinel_two, sizeof (sentinel_two) - 1);

    {
        g_autofree char *expected = jpg_get_output_path (gap_source, 3);
        GError *error = NULL;
        g_autofree char *output_path = jpg_convert_file (gap_source, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (output_path, ==, expected);
        g_assert_true (file_is_jpeg (output_path));
    }

    assert_file_equals (base_target, sentinel_one, sizeof (sentinel_one) - 1);
    assert_file_equals (second_target, sentinel_two, sizeof (sentinel_two) - 1);

    /* A directory occupying a candidate name is skipped as well. */
    g_autofree char *blocked_dir = g_build_filename (gap_dir, "blocked.jpg", NULL);
    g_autofree char *blocked_source = g_build_filename (gap_dir, "blocked.png", NULL);
    g_assert_cmpint (g_mkdir (blocked_dir, 0755), ==, 0);
    GdkPixbuf *blocked_fixture = make_quadrant_pixbuf (FALSE);
    g_assert_true (save_fixture (blocked_fixture, blocked_source, "png"));
    g_object_unref (blocked_fixture);

    {
        g_autofree char *expected = jpg_get_output_path (blocked_source, 1);
        GError *error = NULL;
        g_autofree char *output_path = jpg_convert_file (blocked_source, &error);
        g_assert_no_error (error);
        g_assert_cmpstr (output_path, ==, expected);
        g_assert_true (file_is_jpeg (output_path));
    }

    g_assert_true (g_file_test (blocked_dir, G_FILE_TEST_IS_DIR));
    assert_no_temp_files (gap_dir);
    remove_temp_dir (gap_dir);
}

static void
test_atomic_overwrite_and_failures (void)
{
    g_autofree char *dir = make_temp_dir ();

    static const char corrupt[] = "this is not a png";
    g_autofree char *broken_path = g_build_filename (dir, "broken.png", NULL);
    g_autofree char *missing_path = g_build_filename (dir, "missing.png", NULL);
    g_autofree char *jpeg_path = g_build_filename (dir, "already.jpg", NULL);
    g_autofree char *mislabeled_path = g_build_filename (dir, "mislabeled.png", NULL);
    g_autofree char *text_path = g_build_filename (dir, "notes.txt", NULL);
    g_autofree char *clash_source = g_build_filename (dir, "clash.png", NULL);
    g_autofree char *clash_target = g_build_filename (dir, "clash.jpg", NULL);

    write_bytes (broken_path, corrupt, sizeof (corrupt) - 1);
    write_bytes (text_path, "hello", 5);
    write_bytes (clash_source, corrupt, sizeof (corrupt) - 1);

    static const char sentinel[] = "keep-this-target";
    write_bytes (clash_target, sentinel, sizeof (sentinel) - 1);

    GdkPixbuf *jpeg_fixture = make_quadrant_pixbuf (FALSE);
    g_assert_true (save_fixture (jpeg_fixture, jpeg_path, "jpeg"));
    g_assert_true (save_fixture (jpeg_fixture, mislabeled_path, "jpeg"));
    g_object_unref (jpeg_fixture);

    GError *error = NULL;

    g_autofree char *broken_output = jpg_convert_file (broken_path, &error);
    g_assert_null (broken_output);
    g_assert_nonnull (error);
    g_clear_error (&error);
    g_assert_false (g_file_test (g_build_filename (dir, "broken.jpg", NULL), G_FILE_TEST_EXISTS));

    g_autofree char *missing_output = jpg_convert_file (missing_path, &error);
    g_assert_null (missing_output);
    g_assert_nonnull (error);
    g_clear_error (&error);

    assert_failure (jpeg_path, G_IO_ERROR_NOT_SUPPORTED, &error);
    assert_failure (mislabeled_path, G_IO_ERROR_NOT_SUPPORTED, &error);
    assert_failure (text_path, G_IO_ERROR_NOT_SUPPORTED, &error);

    g_autofree char *clash_output = jpg_convert_file (clash_source, &error);
    g_assert_null (clash_output);
    g_assert_nonnull (error);
    g_clear_error (&error);
    assert_file_equals (clash_target, sentinel, sizeof (sentinel) - 1);
    g_assert_false (g_file_test (g_build_filename (dir, "clash-1.jpg", NULL), G_FILE_TEST_EXISTS));

    assert_no_temp_files (dir);
    g_assert_cmpuint (count_dir_entries (dir), ==, 6);
    remove_temp_dir (dir);
}

static void
test_permissions (void)
{
    g_autofree char *dir = make_temp_dir ();
    g_autofree char *source_path = g_build_filename (dir, "mode.png", NULL);
    g_autofree char *first_target = g_build_filename (dir, "mode.jpg", NULL);
    g_autofree char *second_target = g_build_filename (dir, "mode-1.jpg", NULL);

    GdkPixbuf *fixture = make_quadrant_pixbuf (FALSE);
    g_assert_true (save_fixture (fixture, source_path, "png"));
    g_object_unref (fixture);

    g_assert_cmpint (g_chmod (source_path, 0640), ==, 0);

    GError *error = NULL;
    g_autofree char *output_path = jpg_convert_file (source_path, &error);
    g_assert_no_error (error);
    g_assert_cmpstr (output_path, ==, first_target);

    GStatBuf stat_buf;
    g_assert_cmpint (g_stat (first_target, &stat_buf), ==, 0);
    g_assert_cmpuint (stat_buf.st_mode & 0777, ==, 0640);

    g_assert_cmpint (g_chmod (source_path, 0600), ==, 0);
    g_clear_pointer (&output_path, g_free);
    output_path = jpg_convert_file (source_path, &error);
    g_assert_no_error (error);
    g_assert_cmpstr (output_path, ==, second_target);

    g_assert_cmpint (g_stat (second_target, &stat_buf), ==, 0);
    g_assert_cmpuint (stat_buf.st_mode & 0777, ==, 0600);

    remove_temp_dir (dir);
}

static void
test_readonly_directory (void)
{
    if (geteuid () == 0)
    {
        g_test_message ("root ignores directory permissions; skipping");
        return;
    }

    g_autofree char *dir = make_temp_dir ();
    g_autofree char *source_path = g_build_filename (dir, "locked.png", NULL);
    g_autofree char *target_path = g_build_filename (dir, "locked.jpg", NULL);

    GdkPixbuf *fixture = make_quadrant_pixbuf (FALSE);
    g_assert_true (save_fixture (fixture, source_path, "png"));
    g_object_unref (fixture);

    g_assert_cmpint (g_chmod (dir, 0555), ==, 0);

    GError *error = NULL;
    g_autofree char *output_path = jpg_convert_file (source_path, &error);
    g_assert_null (output_path);
    g_assert_nonnull (error);
    g_clear_error (&error);

    g_assert_cmpint (g_chmod (dir, 0755), ==, 0);
    g_assert_false (g_file_test (target_path, G_FILE_TEST_EXISTS));
    g_assert_cmpuint (count_dir_entries (dir), ==, 1);

    remove_temp_dir (dir);
}

static void
test_unicode_filename (void)
{
    g_autofree char *dir = make_temp_dir ();
    g_autofree char *source_path = g_build_filename (dir, "café 猫.png", NULL);
    g_autofree char *expected_output = jpg_get_output_path (source_path, 0);
    g_autofree char *expected_second = jpg_get_output_path (source_path, 1);

    GdkPixbuf *fixture = make_quadrant_pixbuf (FALSE);
    g_assert_true (save_fixture (fixture, source_path, "png"));
    g_object_unref (fixture);

    GError *error = NULL;
    g_autofree char *output_path = jpg_convert_file (source_path, &error);
    g_assert_no_error (error);
    g_assert_cmpstr (output_path, ==, expected_output);
    g_assert_true (g_file_test (output_path, G_FILE_TEST_IS_REGULAR));
    g_assert_true (file_is_jpeg (output_path));

    g_clear_pointer (&output_path, g_free);
    output_path = jpg_convert_file (source_path, &error);
    g_assert_no_error (error);
    g_assert_cmpstr (output_path, ==, expected_second);
    g_assert_true (file_is_jpeg (output_path));

    assert_no_temp_files (dir);
    g_assert_cmpuint (count_dir_entries (dir), ==, 3);
    remove_temp_dir (dir);
}

/* Minimal little-endian uncompressed RGB TIFF with Orientation = 6. */
static void
append_le16 (GByteArray *bytes,
             guint16     value)
{
    guint8 encoded[2] = {
        (guint8) (value & 0xff),
        (guint8) ((value >> 8) & 0xff),
    };
    g_byte_array_append (bytes, encoded, sizeof (encoded));
}

static void
append_le32 (GByteArray *bytes,
             guint32     value)
{
    guint8 encoded[4] = {
        (guint8) (value & 0xff),
        (guint8) ((value >> 8) & 0xff),
        (guint8) ((value >> 16) & 0xff),
        (guint8) ((value >> 24) & 0xff),
    };
    g_byte_array_append (bytes, encoded, sizeof (encoded));
}

static void
append_ifd_entry (GByteArray *bytes,
                  guint16     tag,
                  guint16     type,
                  guint32     count,
                  guint32     value)
{
    append_le16 (bytes, tag);
    append_le16 (bytes, type);
    append_le32 (bytes, count);

    if (type == 3 && count == 1)
    {
        append_le16 (bytes, (guint16) value);
        append_le16 (bytes, 0);
    }
    else
    {
        append_le32 (bytes, value);
    }
}

static void
write_oriented_tiff (const char *path)
{
    const guint32 width = 16;
    const guint32 height = 8;
    const guint32 entry_count = 10;
    const guint32 ifd_offset = 8;
    const guint32 ifd_size = 2 + entry_count * 12 + 4;
    const guint32 bits_offset = ifd_offset + ifd_size;
    const guint32 pixel_offset = bits_offset + 6;
    const guint32 pixel_length = width * height * 3;

    g_autoptr(GByteArray) bytes = g_byte_array_new ();

    /* Header: little-endian TIFF, magic 42, first IFD at byte 8. */
    g_byte_array_append (bytes, (const guint8 *) "II", 2);
    append_le16 (bytes, 42);
    append_le32 (bytes, ifd_offset);

    append_le16 (bytes, (guint16) entry_count);
    append_ifd_entry (bytes, 256, 3, 1, width);          /* ImageWidth */
    append_ifd_entry (bytes, 257, 3, 1, height);         /* ImageLength */
    append_ifd_entry (bytes, 258, 3, 3, bits_offset);    /* BitsPerSample */
    append_ifd_entry (bytes, 259, 3, 1, 1);              /* Compression: none */
    append_ifd_entry (bytes, 262, 3, 1, 2);              /* RGB photometric */
    append_ifd_entry (bytes, 273, 4, 1, pixel_offset);   /* StripOffsets */
    append_ifd_entry (bytes, 274, 3, 1, 6);              /* Orientation: 90 CW */
    append_ifd_entry (bytes, 277, 3, 1, 3);              /* SamplesPerPixel */
    append_ifd_entry (bytes, 278, 4, 1, height);         /* RowsPerStrip */
    append_ifd_entry (bytes, 279, 4, 1, pixel_length);   /* StripByteCounts */
    append_le32 (bytes, 0);                              /* Next IFD: none */

    append_le16 (bytes, 8);
    append_le16 (bytes, 8);
    append_le16 (bytes, 8);

    /* Stored 16x8 quadrants: red top-left, green top-right,
     * blue bottom-left, white bottom-right. */
    for (guint32 y = 0; y < height; y++)
    {
        for (guint32 x = 0; x < width; x++)
        {
            guint8 pixel[3];

            if (x < width / 2 && y < height / 2)
            {
                pixel[0] = 255; pixel[1] = 0; pixel[2] = 0;
            }
            else if (x >= width / 2 && y < height / 2)
            {
                pixel[0] = 0; pixel[1] = 255; pixel[2] = 0;
            }
            else if (x < width / 2)
            {
                pixel[0] = 0; pixel[1] = 0; pixel[2] = 255;
            }
            else
            {
                pixel[0] = 255; pixel[1] = 255; pixel[2] = 255;
            }

            g_byte_array_append (bytes, pixel, sizeof (pixel));
        }
    }

    write_bytes (path, bytes->data, bytes->len);
}

static void
test_orientation_applied (void)
{
    if (!jpg_path_is_supported ("rotated.tiff"))
    {
        g_test_message ("skipping orientation: no TIFF GdkPixbuf loader");
        return;
    }

    g_autofree char *dir = make_temp_dir ();
    g_autofree char *source_path = g_build_filename (dir, "rotated.tiff", NULL);
    g_autofree char *expected_output = jpg_get_output_path (source_path, 0);

    write_oriented_tiff (source_path);

    g_autoptr(GdkPixbuf) loaded = load_pixbuf (source_path);
    g_assert_cmpint (gdk_pixbuf_get_width (loaded), ==, 16);
    g_assert_cmpint (gdk_pixbuf_get_height (loaded), ==, 8);
    const char *orientation = gdk_pixbuf_get_option (loaded, "orientation");
    g_assert_nonnull (orientation);
    g_assert_cmpstr (orientation, !=, "1");

    g_autoptr(GdkPixbuf) expected = gdk_pixbuf_apply_embedded_orientation (loaded);
    g_assert_nonnull (expected);
    g_assert_cmpint (gdk_pixbuf_get_width (expected), ==, 8);
    g_assert_cmpint (gdk_pixbuf_get_height (expected), ==, 16);

    GError *error = NULL;
    g_autofree char *output_path = jpg_convert_file (source_path, &error);
    g_assert_no_error (error);
    g_assert_cmpstr (output_path, ==, expected_output);

    g_autoptr(GdkPixbuf) result = load_pixbuf (output_path);
    g_assert_cmpint (gdk_pixbuf_get_width (result), ==, gdk_pixbuf_get_width (expected));
    g_assert_cmpint (gdk_pixbuf_get_height (result), ==, gdk_pixbuf_get_height (expected));

    /* The 16x8 source must be rotated to 8x16 and match GdkPixbuf's
     * orientation-applied pixels in all four quadrant centers. */
    static const int samples[4][2] = {
        {2, 4}, {6, 4}, {2, 12}, {6, 12},
    };
    for (guint i = 0; i < G_N_ELEMENTS (samples); i++)
    {
        guint red, green, blue;
        pixel_rgb (expected, samples[i][0], samples[i][1], &red, &green, &blue);
        assert_color_approx (result, samples[i][0], samples[i][1],
                             (int) red, (int) green, (int) blue, 45);
    }

    remove_temp_dir (dir);
}

int
main (int    argc,
      char **argv)
{
    g_test_init (&argc, &argv, NULL);

    g_test_add_func ("/jpg/output-paths", test_output_paths);
    g_test_add_func ("/jpg/formats", test_formats);
    g_test_add_func ("/jpg/read-only-formats", test_read_only_formats);
    g_test_add_func ("/jpg/alpha-on-white", test_alpha_flattened_on_white);
    g_test_add_func ("/jpg/collision-suffixes", test_collision_suffixes);
    g_test_add_func ("/jpg/atomic-overwrite-and-failures", test_atomic_overwrite_and_failures);
    g_test_add_func ("/jpg/permissions", test_permissions);
    g_test_add_func ("/jpg/readonly-directory", test_readonly_directory);
    g_test_add_func ("/jpg/unicode-filename", test_unicode_filename);
    g_test_add_func ("/jpg/orientation", test_orientation_applied);

    return g_test_run ();
}
