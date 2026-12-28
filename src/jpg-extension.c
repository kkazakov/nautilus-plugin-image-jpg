#include <nautilus-extension.h>

#include "jpg.h"

#define IMAGE_JPG_MENU_ITEM_NAME "NautilusImageJpg::convert-to-jpeg"
#define IMAGE_JPG_MENU_ITEM_LABEL "Convert to JPEG"
#define IMAGE_JPG_ACTION_KEY "image-jpg-paths"
#define IMAGE_JPG_NOTIFICATION_ID "image-jpg-result"

typedef struct
{
    GObject parent_instance;
} ImageJpgProvider;

typedef struct
{
    GObjectClass parent_class;
} ImageJpgProviderClass;

static void image_jpg_provider_menu_provider_init (NautilusMenuProviderInterface *iface);

G_DEFINE_DYNAMIC_TYPE_EXTENDED (ImageJpgProvider, image_jpg_provider,
                                G_TYPE_OBJECT, 0,
                                G_IMPLEMENT_INTERFACE (NAUTILUS_TYPE_MENU_PROVIDER,
                                                       image_jpg_provider_menu_provider_init))

#define IMAGE_JPG_TYPE_PROVIDER (image_jpg_provider_get_type ())

typedef struct
{
    GPtrArray *paths;
    GPtrArray *outputs;
    GPtrArray *errors;
} ConversionJob;

static void
conversion_job_free (ConversionJob *job)
{
    g_ptr_array_unref (job->paths);
    g_ptr_array_unref (job->outputs);
    g_ptr_array_unref (job->errors);
    g_free (job);
}

static ConversionJob *
conversion_job_new (GPtrArray *paths)
{
    ConversionJob *job = g_new0 (ConversionJob, 1);

    job->paths = g_ptr_array_new_with_free_func (g_free);
    job->outputs = g_ptr_array_new_with_free_func (g_free);
    job->errors = g_ptr_array_new_with_free_func (g_free);

    for (guint i = 0; i < paths->len; i++)
        g_ptr_array_add (job->paths, g_strdup (paths->pdata[i]));

    return job;
}

static void
conversion_task_thread (GTask        *task,
                        gpointer      source_object,
                        gpointer      task_data,
                        GCancellable *cancellable)
{
    ConversionJob *job = task_data;

    for (guint i = 0; i < job->paths->len; i++)
    {
        const char *path = job->paths->pdata[i];
        GError *error = NULL;
        char *output_path = jpg_convert_file (path, &error);

        if (output_path != NULL)
        {
            g_ptr_array_add (job->outputs, g_path_get_basename (output_path));
            g_free (output_path);
            continue;
        }

        g_autofree char *name = g_path_get_basename (path);
        g_ptr_array_add (job->errors,
                         g_strdup_printf ("%s: %s",
                                          name,
                                          error != NULL ? error->message : "Unknown error"));
        g_clear_error (&error);
    }

    g_task_return_boolean (task, TRUE);
}

static void
show_notification (const char           *title,
                   const char           *body,
                   GNotificationPriority  priority)
{
    GApplication *application = g_application_get_default ();

    /* In Nautilus this is the running Files application. Tests have none. */
    if (application == NULL || !g_application_get_is_registered (application))
    {
        g_debug ("image-jpg: %s — %s", title, body);
        return;
    }

    GNotification *notification = g_notification_new (title);
    g_notification_set_body (notification, body);
    g_notification_set_priority (notification, priority);
    g_application_send_notification (application, IMAGE_JPG_NOTIFICATION_ID, notification);
    g_object_unref (notification);
}

static void
notify_job_result (ConversionJob *job)
{
    guint total = job->paths->len;
    guint converted = job->outputs->len;
    guint failed = job->errors->len;

    g_autofree char *title = NULL;
    g_autofree char *body = NULL;
    GNotificationPriority priority = G_NOTIFICATION_PRIORITY_NORMAL;

    if (failed == 0)
    {
        title = g_strdup ("Converted to JPEG");
        if (total == 1)
            body = g_strdup (job->outputs->pdata[0]);
        else
            body = g_strdup_printf ("%u images saved", converted);
    }
    else if (converted == 0)
    {
        priority = G_NOTIFICATION_PRIORITY_HIGH;
        title = g_strdup (total == 1
                          ? "Could not convert to JPEG"
                          : "Could not convert images to JPEG");
        if (failed == 1)
            body = g_strdup (job->errors->pdata[0]);
        else
            body = g_strdup_printf ("%s (and %u more errors)",
                                    (const char *) job->errors->pdata[0],
                                    failed - 1);
    }
    else
    {
        priority = G_NOTIFICATION_PRIORITY_HIGH;
        title = g_strdup_printf ("Converted %u of %u images to JPEG", converted, total);
        if (failed == 1)
            body = g_strdup (job->errors->pdata[0]);
        else
            body = g_strdup_printf ("%s (and %u more errors)",
                                    (const char *) job->errors->pdata[0],
                                    failed - 1);
    }

    show_notification (title, body, priority);
}

static void
conversion_task_done (GObject      *source_object,
                      GAsyncResult *result,
                      gpointer      user_data)
{
    g_autoptr(GError) error = NULL;

    if (!g_task_propagate_boolean (G_TASK (result), &error))
    {
        g_warning ("image-jpg: conversion task failed: %s", error->message);
        return;
    }

    notify_job_result (g_task_get_task_data (G_TASK (result)));
}

static void
image_jpg_provider_activate_item (NautilusMenuItem *item,
                                  gpointer          user_data)
{
    GPtrArray *paths = g_object_get_data (G_OBJECT (item), IMAGE_JPG_ACTION_KEY);
    if (paths == NULL || paths->len == 0)
        return;

    ConversionJob *job = conversion_job_new (paths);
    GTask *task = g_task_new (NULL, NULL, conversion_task_done, NULL);
    g_task_set_task_data (task, job, (GDestroyNotify) conversion_job_free);
    g_task_run_in_thread (task, conversion_task_thread);
    g_object_unref (task);
}

static char *
get_local_path (NautilusFileInfo *file_info)
{
    GFile *location = nautilus_file_info_get_location (file_info);
    if (location == NULL)
        return NULL;

    char *path = g_file_get_path (location);
    g_object_unref (location);
    return path;
}

static gboolean
file_info_is_convertible (NautilusFileInfo *file_info,
                          char            **path_out)
{
    if (nautilus_file_info_is_gone (file_info) ||
        nautilus_file_info_get_file_type (file_info) != G_FILE_TYPE_REGULAR)
        return FALSE;

    g_autofree char *mime_type = nautilus_file_info_get_mime_type (file_info);
    if (mime_type == NULL ||
        !g_content_type_is_a (mime_type, "image/*") ||
        g_content_type_is_a (mime_type, "image/jpeg"))
        return FALSE;

    char *path = get_local_path (file_info);
    if (path == NULL)
        return FALSE;

    if (!jpg_path_is_supported (path))
    {
        g_free (path);
        return FALSE;
    }

    *path_out = path;
    return TRUE;
}

static GList *
image_jpg_provider_get_file_items (NautilusMenuProvider *provider,
                                   GList                *files)
{
    if (files == NULL)
        return NULL;

    g_autoptr(GPtrArray) paths = g_ptr_array_new_with_free_func (g_free);

    for (GList *l = files; l != NULL; l = l->next)
    {
        char *path = NULL;
        if (!file_info_is_convertible (NAUTILUS_FILE_INFO (l->data), &path))
            return NULL;

        g_ptr_array_add (paths, path);
    }

    NautilusMenuItem *item = nautilus_menu_item_new (IMAGE_JPG_MENU_ITEM_NAME,
                                                     IMAGE_JPG_MENU_ITEM_LABEL,
                                                     NULL,
                                                     NULL);
    g_object_set_data_full (G_OBJECT (item),
                            IMAGE_JPG_ACTION_KEY,
                            g_ptr_array_ref (paths),
                            (GDestroyNotify) g_ptr_array_unref);
    g_signal_connect (item, "activate",
                      G_CALLBACK (image_jpg_provider_activate_item), NULL);

    return g_list_append (NULL, item);
}

static void
image_jpg_provider_class_init (ImageJpgProviderClass *klass)
{
}

static void
image_jpg_provider_class_finalize (ImageJpgProviderClass *klass)
{
}

static void
image_jpg_provider_init (ImageJpgProvider *self)
{
}

static void
image_jpg_provider_menu_provider_init (NautilusMenuProviderInterface *iface)
{
    iface->get_file_items = image_jpg_provider_get_file_items;
}

static GType image_jpg_module_types[1];

void
nautilus_module_initialize (GTypeModule *module)
{
    image_jpg_provider_register_type (module);
    image_jpg_module_types[0] = IMAGE_JPG_TYPE_PROVIDER;
}

void
nautilus_module_shutdown (void)
{
}

void
nautilus_module_list_types (const GType **types,
                            int          *num_types)
{
    *types = image_jpg_module_types;
    *num_types = G_N_ELEMENTS (image_jpg_module_types);
}
