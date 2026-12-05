/* Include the implementation so the internal API handler can be tested directly. */
#include "../web.c"
#include <glib/gstdio.h>
#include <stdio.h>

static void set_param(GHashTable *params, const char *key, const char *value) {
    g_hash_table_replace(params, g_strdup(key), g_strdup(value));
}

int main(void) {
    int result = 1;
    GError *error = NULL;
    char *subscriptions_path = NULL;
    int fd = g_file_open_tmp("parking-vip-subscriptions-XXXXXX", &subscriptions_path, &error);
    if (fd < 0) {
        g_printerr("Could not create temporary subscriptions file: %s\n", error->message);
        g_clear_error(&error);
        return 1;
    }
    g_close(fd, NULL);
    g_unlink(subscriptions_path);

    ParkConfig config;
    park_config_default(&config);
    ParkingManager *pm = park_new(&config);
    GHashTable *params = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    GString *response = g_string_new(NULL);
    if (!pm) {
        g_printerr("Could not create parking manager.\n");
        goto done;
    }
    park_set_subscriptions_file(pm, subscriptions_path);
    set_param(params, "uid", "cash-customer");
    set_param(params, "plate", "123TN4567");
    set_param(params, "pay", "cash");
    set_param(params, "card", "");

    api_subscribe(pm, params, response);
    if (!strstr(response->str, "\"code\":\"card_required\"") ||
        park_vip_is_active(pm, "cash-customer")) {
        g_printerr("VIP subscription should reject cash payment without a card reference.\n");
        goto done;
    }

    g_string_truncate(response, 0);
    set_param(params, "pay", "card");
    set_param(params, "card", "   ");
    api_subscribe(pm, params, response);
    if (!strstr(response->str, "\"code\":\"card_required\"") ||
        park_vip_is_active(pm, "cash-customer")) {
        g_printerr("VIP subscription should reject an empty card reference.\n");
        goto done;
    }

    g_string_truncate(response, 0);
    set_param(params, "card", "CARD-TEST-1");
    api_subscribe(pm, params, response);
    if (!strstr(response->str, "\"code\":\"subscribed\"") ||
        !park_vip_is_active(pm, "cash-customer")) {
        g_printerr("VIP subscription should accept card payment with a reference.\n");
        goto done;
    }

    g_string_truncate(response, 0);
    api_cancel_subscription(pm, params, response);
    if (!strstr(response->str, "\"code\":\"cancelled\"") ||
        park_vip_is_active(pm, "cash-customer")) {
        g_printerr("VIP cancellation should persist after a subscription file already exists.\n");
        goto done;
    }

    ParkingManager *reloaded = park_new(&config);
    if (!reloaded || storage_load_subscriptions(subscriptions_path, reloaded) != 0 ||
        park_vip_is_active(reloaded, "cash-customer")) {
        g_printerr("Cancelled VIP subscriptions should remain cancelled after reload.\n");
        if (reloaded) park_free(reloaded);
        goto done;
    }
    park_free(reloaded);
    result = 0;

done:
    if (pm) park_free(pm);
    g_hash_table_unref(params);
    g_string_free(response, TRUE);
    g_unlink(subscriptions_path);
    g_free(subscriptions_path);
    return result;
}
