// ============================================================================
// Application: MRE API Support Checker (Ver. 1.2)
// Target: MediaTek MRE 2.0 / 2.5 / 3.0 (C/C++ Runtime)
// ============================================================================

#include <string.h>
#include <stdlib.h>
#include <stdio.h>

#include "vmsys.h"
#include "vmio.h"
#include "vmgraph.h"
#include "vmchset.h"
#include "vmtimer.h"
#include "vmstdlib.h"
extern "C" VMINT (*vm_get_sym_entry)(char* symbol);

#define MAX_HELP_LINES           96
#define TEXT_LINE_STRIDE         96
#define STYLE_HL_ON              ((VMWCHAR)0x0001)
#define STYLE_HL_OFF             ((VMWCHAR)0x0002)
#define ENGINE_TIMER_MS          80
#define NUMERIC_INPUT_TIMEOUT_MS 1200

// ============================================================================
// MODULE 1: Color Helpers & Themes
// ============================================================================
static vm_graphic_color make_color(VMUINT8 r, VMUINT8 g, VMUINT8 b) {
    vm_graphic_color c;
    c.vm_color_565 = VM_COLOR_888_TO_565(r, g, b);
    c.vm_color_888 = ((VMUINT32)b << 16) | ((VMUINT32)g << 8) | (VMUINT32)r;
    return c;
}

static vm_graphic_color lerp_color(vm_graphic_color a, vm_graphic_color b, int pct_b) {
    if (pct_b <= 0) return a;
    if (pct_b >= 100) return b;
    int ar = (int)(a.vm_color_888 & 0xFF), ag = (int)((a.vm_color_888 >> 8) & 0xFF), ab = (int)((a.vm_color_888 >> 16) & 0xFF);
    int br = (int)(b.vm_color_888 & 0xFF), bg = (int)((b.vm_color_888 >> 8) & 0xFF), bb = (int)((b.vm_color_888 >> 16) & 0xFF);
    return make_color(
        (VMUINT8)(ar + ((br - ar) * pct_b) / 100),
        (VMUINT8)(ag + ((bg - ag) * pct_b) / 100),
        (VMUINT8)(ab + ((bb - ab) * pct_b) / 100)
    );
}

static int color_luma(vm_graphic_color c) {
    int r = (int)(c.vm_color_888 & 0xFF), g = (int)((c.vm_color_888 >> 8) & 0xFF), b = (int)((c.vm_color_888 >> 16) & 0xFF);
    return (299 * r + 587 * g + 114 * b) / 1000;
}

enum ThemeID {
    THEME_BASIC_LIGHT = 0, THEME_BASIC_DARK, THEME_MINT, THEME_OCEAN,
    THEME_RED_VELVET, THEME_BUSINESS_GOLD, THEME_SUNBEAM_GLOW, THEME_COUNT
};

struct Theme {
    const char* name;
    vm_graphic_color bg, header_bg, header_text, item_text, item_playing, item_playing_selected;
    vm_graphic_color item_selected_bg, item_selected_text, marquee_bg, marquee_text;
    vm_graphic_color softkey_bg, softkey_text, popup_bg, popup_border;
};

static const Theme g_themes[THEME_COUNT] = {
    { "Basic Light",
      make_color(224,226,232), make_color(185,192,204), make_color(15,15,15),
      make_color(25,25,25), make_color(0,128,45), make_color(150,255,165),
      make_color(0,95,195), make_color(255,255,255), make_color(202,208,220), make_color(180,90,0),
      make_color(185,192,204), make_color(0,0,0), make_color(240,243,248), make_color(90,98,112) },
    { "Basic Dark",
      make_color(16,16,18), make_color(32,34,38), make_color(242,242,245),
      make_color(205,208,214), make_color(60,220,75), make_color(160,255,120),
      make_color(42,95,165), make_color(255,255,255), make_color(24,26,30), make_color(255,180,30),
      make_color(32,34,38), make_color(230,230,235), make_color(30,32,38), make_color(110,120,138) },
    { "Mint",
      make_color(20,52,38), make_color(12,34,24), make_color(175,245,210),
      make_color(150,220,182), make_color(55,255,145), make_color(255,245,130),
      make_color(38,105,76), make_color(255,255,255), make_color(14,40,28), make_color(255,215,90),
      make_color(12,34,24), make_color(175,245,210), make_color(18,46,34), make_color(65,145,105) },
    { "Ocean",
      make_color(10,25,47), make_color(15,42,74), make_color(115,255,225),
      make_color(155,170,200), make_color(0,255,185), make_color(255,240,120),
      make_color(28,78,132), make_color(255,255,255), make_color(15,35,60), make_color(255,205,80),
      make_color(15,42,74), make_color(115,255,225), make_color(17,45,80), make_color(20,160,255) },
    { "Red Velvet",
      make_color(32,8,14), make_color(64,12,24), make_color(255,215,225),
      make_color(225,190,200), make_color(110,245,140), make_color(255,235,130),
      make_color(130,28,52), make_color(255,255,255), make_color(48,10,20), make_color(255,195,90),
      make_color(64,12,24), make_color(255,215,225), make_color(45,10,18), make_color(185,48,78) },
    { "Business Gold",
      make_color(36,30,24), make_color(58,48,36), make_color(230,198,85),
      make_color(214,204,190), make_color(120,235,110), make_color(150,255,140),
      make_color(105,82,56), make_color(255,248,220), make_color(46,38,28), make_color(255,210,70),
      make_color(58,48,36), make_color(230,198,85), make_color(48,40,32), make_color(165,132,62) },
    { "Sunbeam Glow",
      make_color(82,38,0), make_color(52,22,0), make_color(255,225,100),
      make_color(255,205,130), make_color(130,255,110), make_color(160,255,140),
      make_color(150,72,0), make_color(255,255,255), make_color(64,28,0), make_color(255,230,60),
      make_color(52,22,0), make_color(255,225,100), make_color(66,30,0), make_color(205,108,15) }
};

// ============================================================================
// MODULE 2: API Catalog & Categories (Doc + Extra Symbols)
// ============================================================================
enum ApiCategoryID {
    CAT_SYSTEM = 0,
    CAT_MEMORY,
    CAT_APPMGR,
    CAT_FILEIO,
    CAT_STDLIB,
    CAT_CHARSET,
    CAT_RES_SO,
    CAT_GFX_CORE,
    CAT_GFX_DRAW,
    CAT_UI_INPUT,
    CAT_AUDIO,
    CAT_BITSTREAM,
    CAT_VIDEO_CAM,
    CAT_TIMER_SENSOR,
    CAT_BT_CM,
    CAT_BT_SPP,
    CAT_SIM_TEL,
    CAT_SMS_MMS_PHB,
    CAT_GPS_CELL,
    CAT_NET_SOC,
    CAT_HTTP_SSL,
    CAT_SEC_XML_UART,
    CAT_COUNT
};

struct CategoryDef {
    const char* name;
};

static const CategoryDef g_cats[CAT_COUNT] = {
    { "System & Process" },
    { "Memory & C Runtime" },
    { "App Mgr & Payment" },
    { "File I/O & Storage" },
    { "Strings & Stdlib" },
    { "Charset & Multi-Lang" },
    { "Resources & Shared Lib" },
    { "Graphics: Core & Layers" },
    { "Graphics: Draw & Text" },
    { "Status Bar & Input" },
    { "Audio & MIDI" },
    { "Bitstream Audio" },
    { "Video & Camera" },
    { "Timers & Sensors" },
    { "BT CM & Watch Noti" },
    { "BT SPP Profile" },
    { "SIM & Telephony" },
    { "SMS, MMS & Phonebook" },
    { "GPS & Cell Info" },
    { "Sockets, Wi-Fi & Net" },
    { "HTTP, HTTPS, SSL & PN" },
    { "Crypto, XML & UART" }
};

struct ApiEntry {
    const char* name;
    VMUINT8 cat;
    VMUINT8 in_docs; // 1 = in MRE_Full_API_Optimized.txt, 0 = extra/undocumented
};

static const ApiEntry g_apis[] = {
    // --- CAT_SYSTEM ---
    { "vm_get_sym_entry", CAT_SYSTEM, 0 },
    { "vm_main", CAT_SYSTEM, 1 },
    { "vm_exit_app", CAT_SYSTEM, 1 },
    { "vm_reg_sysevt_callback", CAT_SYSTEM, 1 },
    { "vm_reg_msg_proc", CAT_SYSTEM, 1 },
    { "vm_reg_func_callback", CAT_SYSTEM, 1 },
    { "vm_post_msg", CAT_SYSTEM, 1 },
    { "vm_send_msg", CAT_SYSTEM, 1 },
    { "vm_start_app", CAT_SYSTEM, 1 },
    { "vm_start_app_with_para", CAT_SYSTEM, 1 },
    { "vm_pmng_get_app_handle", CAT_SYSTEM, 1 },
    { "vm_pmng_get_current_handle", CAT_SYSTEM, 1 },
    { "vm_pmng_get_handle", CAT_SYSTEM, 1 },
    { "vm_pmng_get_process_list", CAT_SYSTEM, 1 },
    { "vm_pmng_get_process_property", CAT_SYSTEM, 1 },
    { "vm_pmng_set_bg", CAT_SYSTEM, 1 },
    { "vm_pmng_set_fg", CAT_SYSTEM, 1 },
    { "vm_pmng_state", CAT_SYSTEM, 1 },
    { "vm_pmng_set_ctx", CAT_SYSTEM, 0 },
    { "vm_pmng_reset_ctx", CAT_SYSTEM, 0 },
    { "vm_pmng_set_event_filter", CAT_SYSTEM, 0 },
    { "vm_pmng_restore_default_event_filter", CAT_SYSTEM, 0 },
    { "vm_pmng_send_app_sys_event", CAT_SYSTEM, 0 },
    { "vm_appcomm_init", CAT_SYSTEM, 1 },
    { "vm_appcomm_reg_msg_proc", CAT_SYSTEM, 1 },
    { "vm_appcomm_dereg_msg_proc", CAT_SYSTEM, 1 },
    { "vm_appcomm_dispatch_msg", CAT_SYSTEM, 1 },
    { "vm_appcomm_post_msg", CAT_SYSTEM, 1 },
    { "vm_appcomm_send_msg", CAT_SYSTEM, 1 },
    { "vm_switch_power_saving_mode", CAT_SYSTEM, 1 },
    { "vm_get_tick_count", CAT_SYSTEM, 1 },
    { "vm_get_time", CAT_SYSTEM, 1 },
    { "vm_get_curr_utc", CAT_SYSTEM, 1 },
    { "vm_get_utc", CAT_SYSTEM, 1 },
    { "vm_get_sys_time_zone", CAT_SYSTEM, 1 },
    { "vm_get_sys_scene", CAT_SYSTEM, 1 },
    { "vm_get_sys_property", CAT_SYSTEM, 1 },
    { "vm_get_battery_level", CAT_SYSTEM, 1 },
    { "vm_get_device_info", CAT_SYSTEM, 1 },
    { "vm_get_exec_filename", CAT_SYSTEM, 1 },
    { "vm_get_mre_modules", CAT_SYSTEM, 1 },
    { "vm_get_mre_total_mem_size", CAT_SYSTEM, 1 },
    { "vm_get_mre_version", CAT_SYSTEM, 1 },
    { "vm_get_mainlcd_brightness", CAT_SYSTEM, 1 },
    { "vm_set_mainlcd_brightness", CAT_SYSTEM, 1 },
    { "vm_setting_get_date_format", CAT_SYSTEM, 1 },
    { "vm_setting_get_date_seperator", CAT_SYSTEM, 1 },
    { "vm_setting_get_time_format", CAT_SYSTEM, 1 },
    { "vm_settings_set_tone", CAT_SYSTEM, 1 },
    { "vm_settings_set_wallpaper", CAT_SYSTEM, 1 },
    { "vm_sla_custom_logging", CAT_SYSTEM, 1 },
    { "vm_app_log", CAT_SYSTEM, 0 },
    { "vm_log_init", CAT_SYSTEM, 0 },
    { "vm_log_close", CAT_SYSTEM, 0 },
    { "vm_set_log_level", CAT_SYSTEM, 0 },
    { "vm_get_customer_name", CAT_SYSTEM, 0 },
    { "vm_get_origin_release_verno", CAT_SYSTEM, 0 },
    { "vm_create_service", CAT_SYSTEM, 0 },
    { "vm_selector_run", CAT_SYSTEM, 0 },
    { "vm_alarm_set", CAT_SYSTEM, 0 },
    { "vm_alarm_cancel", CAT_SYSTEM, 0 },
    { "vm_java_is_removed", CAT_SYSTEM, 0 },
    { "vm_process_java_app", CAT_SYSTEM, 0 },
    { "vm_update_check_version", CAT_SYSTEM, 1 },
    { "vm_update_download", CAT_SYSTEM, 1 },
    { "vm_update_cancel", CAT_SYSTEM, 1 },
    { "vm_update_update_file", CAT_SYSTEM, 1 },
    { "vm_update_check_launch", CAT_SYSTEM, 0 },

    // --- CAT_MEMORY ---
    { "vm_malloc", CAT_MEMORY, 1 },
    { "vm_calloc", CAT_MEMORY, 1 },
    { "vm_realloc", CAT_MEMORY, 1 },
    { "vm_free", CAT_MEMORY, 1 },
    { "vm_malloc_topmost", CAT_MEMORY, 1 },
    { "vm_realloc_topmost", CAT_MEMORY, 1 },
    { "vm_malloc_nc", CAT_MEMORY, 0 },
    { "vm_malloc_nc_topmost", CAT_MEMORY, 1 },
    { "vm_global_malloc", CAT_MEMORY, 1 },
    { "vm_global_free", CAT_MEMORY, 1 },
    { "vm_global_get_max_alloc_size", CAT_MEMORY, 1 },
    { "vm_get_malloc_stat", CAT_MEMORY, 1 },
    { "srand", CAT_MEMORY, 0 },
    { "strlen", CAT_MEMORY, 0 },
    { "strncpy", CAT_MEMORY, 0 },
    { "strtoi", CAT_MEMORY, 1 },
    { "vm_atof", CAT_MEMORY, 0 },
    { "vm_strtol", CAT_MEMORY, 0 },
    { "vm_memcpy", CAT_MEMORY, 0 },
    { "vm_sprintf", CAT_MEMORY, 0 },
    { "vm_sscanf", CAT_MEMORY, 0 },
    { "vm_vsprintf", CAT_MEMORY, 0 },
    { "vm_vwsprintf", CAT_MEMORY, 0 },

    // --- CAT_APPMGR ---
    { "vm_appmgr_install", CAT_APPMGR, 1 },
    { "vm_appmgr_uninstall", CAT_APPMGR, 1 },
    { "vm_appmgr_is_installed", CAT_APPMGR, 1 },
    { "vm_appmgr_get_installed_list", CAT_APPMGR, 1 },
    { "vm_appmgr_get_install_info", CAT_APPMGR, 1 },
    { "vm_appmgr_get_mem_size", CAT_APPMGR, 1 },
    { "vm_appmgr_activate_launcher", CAT_APPMGR, 1 },
    { "vm_appmgr_activate_screen_lock", CAT_APPMGR, 1 },
    { "vm_appmgr_activate_wallpaper", CAT_APPMGR, 1 },
    { "vm_appmgr_is_launcher_activated", CAT_APPMGR, 1 },
    { "vm_appmgr_is_screen_lock_activated", CAT_APPMGR, 1 },
    { "vm_appmgr_is_wallpaper_activated", CAT_APPMGR, 1 },
    { "vm_appmgr_is_support_launcher", CAT_APPMGR, 1 },
    { "vm_appmgr_is_support_screen_lock", CAT_APPMGR, 1 },
    { "vm_appmgr_is_support_wallpaper", CAT_APPMGR, 1 },
    { "vm_appmgr_is_support_widget", CAT_APPMGR, 1 },
    { "vm_is_support_downloadable_app_icon", CAT_APPMGR, 1 },
    { "vm_get_vm_tag", CAT_APPMGR, 1 },
    { "vm_get_vm_tag_from_rom", CAT_APPMGR, 1 },
    { "vm_get_multi_tags", CAT_APPMGR, 1 },
    { "vm_get_multi_tags_by_lang_id", CAT_APPMGR, 1 },
    { "vm_get_tag_by_lang_id", CAT_APPMGR, 1 },
    { "vm_create_buyer", CAT_APPMGR, 1 },
    { "vm_purchase_item", CAT_APPMGR, 1 },
    { "vm_release_buyer", CAT_APPMGR, 1 },

    // --- CAT_FILEIO ---
    { "vm_file_open", CAT_FILEIO, 1 },
    { "vm_file_close", CAT_FILEIO, 1 },
    { "vm_file_read", CAT_FILEIO, 1 },
    { "vm_file_write", CAT_FILEIO, 1 },
    { "vm_file_seek", CAT_FILEIO, 1 },
    { "vm_file_tell", CAT_FILEIO, 1 },
    { "vm_file_is_eof", CAT_FILEIO, 1 },
    { "vm_file_commit", CAT_FILEIO, 1 },
    { "vm_file_getfilesize", CAT_FILEIO, 1 },
    { "vm_file_delete", CAT_FILEIO, 1 },
    { "vm_file_rename", CAT_FILEIO, 1 },
    { "vm_file_copy", CAT_FILEIO, 1 },
    { "vm_file_copy_abort", CAT_FILEIO, 1 },
    { "vm_file_mkdir", CAT_FILEIO, 1 },
    { "vm_file_rmdir", CAT_FILEIO, 1 },
    { "vm_file_get_attributes", CAT_FILEIO, 1 },
    { "vm_file_set_attributes", CAT_FILEIO, 1 },
    { "vm_file_get_modify_time", CAT_FILEIO, 1 },
    { "vm_file_dummy_function", CAT_FILEIO, 0 },
    { "vm_find_first", CAT_FILEIO, 1 },
    { "vm_find_next", CAT_FILEIO, 1 },
    { "vm_find_close", CAT_FILEIO, 1 },
    { "vm_find_first_ext", CAT_FILEIO, 1 },
    { "vm_find_next_ext", CAT_FILEIO, 1 },
    { "vm_find_close_ext", CAT_FILEIO, 1 },
    { "vm_fs_async_open", CAT_FILEIO, 1 },
    { "vm_fs_async_close", CAT_FILEIO, 1 },
    { "vm_fs_async_read", CAT_FILEIO, 1 },
    { "vm_fs_async_write", CAT_FILEIO, 1 },
    { "vm_fs_async_seek", CAT_FILEIO, 1 },
    { "vm_fs_async_commit", CAT_FILEIO, 1 },
    { "vm_fs_async_delete", CAT_FILEIO, 1 },
    { "vm_fs_async_abort", CAT_FILEIO, 1 },
    { "vm_fs_async_get_working_buf_size", CAT_FILEIO, 0 },
    { "vm_sys_file_open", CAT_FILEIO, 0 },
    { "vm_sys_file_close", CAT_FILEIO, 0 },
    { "vm_sys_file_read", CAT_FILEIO, 0 },
    { "vm_sys_file_write", CAT_FILEIO, 0 },
    { "vm_sys_file_seek", CAT_FILEIO, 0 },
    { "vm_sys_file_delete", CAT_FILEIO, 0 },
    { "vm_sys_file_get_space", CAT_FILEIO, 0 },
    { "vm_storage_open", CAT_FILEIO, 1 },
    { "vm_storage_close", CAT_FILEIO, 1 },
    { "vm_storage_read", CAT_FILEIO, 1 },
    { "vm_storage_write", CAT_FILEIO, 1 },
    { "vm_get_system_driver", CAT_FILEIO, 1 },
    { "vm_get_removable_driver", CAT_FILEIO, 1 },
    { "vm_get_removeable_driver", CAT_FILEIO, 0 },
    { "vm_get_disk_free_space", CAT_FILEIO, 1 },
    { "vm_get_disk_info", CAT_FILEIO, 1 },
    { "vm_get_default_folder_path", CAT_FILEIO, 1 },
    { "vm_get_filename", CAT_FILEIO, 1 },
    { "vm_get_path", CAT_FILEIO, 1 },
    { "vm_tmp_filename", CAT_FILEIO, 0 },

    // --- CAT_STDLIB ---
    { "vm_wstrlen", CAT_STDLIB, 1 },
    { "vm_wstrcpy", CAT_STDLIB, 1 },
    { "vm_safe_wstrcpy", CAT_STDLIB, 1 },
    { "vm_wstrncpy", CAT_STDLIB, 1 },
    { "vm_wstrcat", CAT_STDLIB, 1 },
    { "vm_wstrcmp", CAT_STDLIB, 1 },
    { "vm_wstrcmp_ignore_case", CAT_STDLIB, 0 },
    { "vm_wstarts_with", CAT_STDLIB, 1 },
    { "vm_wends_with", CAT_STDLIB, 1 },
    { "vm_ends_with", CAT_STDLIB, 1 },
    { "vm_string_equals_ignore_case", CAT_STDLIB, 1 },
    { "vm_lower_case", CAT_STDLIB, 1 },
    { "vm_upper_case", CAT_STDLIB, 1 },
    { "get_today_from_2000", CAT_STDLIB, 1 },
    { "vm_create_dyn_array", CAT_STDLIB, 1 },
    { "vm_dyn_array_add", CAT_STDLIB, 1 },
    { "vm_dyn_array_del", CAT_STDLIB, 1 },
    { "vm_dyn_array_del_all", CAT_STDLIB, 1 },
    { "vm_free_dyn_array", CAT_STDLIB, 1 },
    { "vm_create_array_stack", CAT_STDLIB, 1 },
    { "vm_create_linked_stack", CAT_STDLIB, 1 },
    { "vm_destroy_stack", CAT_STDLIB, 1 },
    { "vm_is_empty_stack", CAT_STDLIB, 1 },
    { "vm_is_exist_stack", CAT_STDLIB, 1 },
    { "vm_peek_stack", CAT_STDLIB, 1 },
    { "vm_popup_stack", CAT_STDLIB, 1 },
    { "vm_push_stack", CAT_STDLIB, 1 },
    { "vm_reset_stack", CAT_STDLIB, 1 },
    { "vm_cache_read_char", CAT_STDLIB, 1 },
    { "vm_get_cache_free_space", CAT_STDLIB, 1 },
    { "vm_read_cache", CAT_STDLIB, 1 },
    { "vm_read_line", CAT_STDLIB, 1 },
    { "vm_write_cache", CAT_STDLIB, 1 },

    // --- CAT_CHARSET ---
    { "vm_ascii_to_ucs2", CAT_CHARSET, 1 },
    { "vm_ucs2_to_ascii", CAT_CHARSET, 1 },
    { "vm_gb2312_to_ucs2", CAT_CHARSET, 1 },
    { "vm_ucs2_to_gb2312", CAT_CHARSET, 1 },
    { "vm_chset_convert", CAT_CHARSET, 1 },
    { "vm_ucs2_string_by_ascii", CAT_CHARSET, 0 },
    { "vm_gb2312_string", CAT_CHARSET, 0 },
    { "vm_get_language", CAT_CHARSET, 1 },
    { "vm_get_language_num", CAT_CHARSET, 1 },
    { "vm_get_language_ssc", CAT_CHARSET, 1 },
    { "vm_get_current_lang_country_code", CAT_CHARSET, 1 },
    { "vm_mul_lang_init", CAT_CHARSET, 1 },
    { "vm_mul_lang_deinit", CAT_CHARSET, 1 },
    { "vm_mul_lang_get_lang", CAT_CHARSET, 1 },
    { "vm_mul_lang_set_lang", CAT_CHARSET, 1 },
    { "vm_mul_lang_get_string", CAT_CHARSET, 1 },
    { "vm_graphic_get_string_width_by_id", CAT_CHARSET, 1 },
    { "vm_graphic_textout_by_id", CAT_CHARSET, 1 },

    // --- CAT_RES_SO ---
    { "vm_load_resource", CAT_RES_SO, 1 },
    { "vm_load_resource_from_file", CAT_RES_SO, 1 },
    { "vm_load_resource_use_outside_memory", CAT_RES_SO, 1 },
    { "vm_get_resource_offset", CAT_RES_SO, 1 },
    { "vm_get_resource_offset_from_file", CAT_RES_SO, 1 },
    { "vm_get_res_header", CAT_RES_SO, 0 },
    { "vm_resource_get_data", CAT_RES_SO, 1 },
    { "vm_resource_get_data_from_file", CAT_RES_SO, 1 },
    { "vm_res_init", CAT_RES_SO, 1 },
    { "vm_res_init_with_language", CAT_RES_SO, 1 },
    { "vm_res_deinit", CAT_RES_SO, 1 },
    { "vm_res_delete", CAT_RES_SO, 1 },
    { "vm_res_get_audio", CAT_RES_SO, 1 },
    { "vm_res_get_audio_and_size_from_file", CAT_RES_SO, 1 },
    { "vm_res_get_audio_and_size_from_rom", CAT_RES_SO, 1 },
    { "vm_res_get_image", CAT_RES_SO, 1 },
    { "vm_res_get_image_and_size", CAT_RES_SO, 1 },
    { "vm_res_get_image_and_size_from_file", CAT_RES_SO, 1 },
    { "vm_res_get_image_and_size_from_rom", CAT_RES_SO, 1 },
    { "vm_res_get_image_with_header", CAT_RES_SO, 1 },
    { "vm_res_get_image_and_size_with_header", CAT_RES_SO, 1 },
    { "vm_res_get_string", CAT_RES_SO, 1 },
    { "vm_res_get_string_and_size_from_file", CAT_RES_SO, 1 },
    { "vm_res_get_string_and_size_from_rom", CAT_RES_SO, 1 },
    { "vm_res_get_virtual_image", CAT_RES_SO, 1 },
    { "vm_res_load_image_start", CAT_RES_SO, 1 },
    { "vm_res_load_image_end", CAT_RES_SO, 1 },
    { "vm_reg_res_provider", CAT_RES_SO, 1 },
    { "vm4res", CAT_RES_SO, 0 },
    { "vm_load_library", CAT_RES_SO, 1 },
    { "vm_load_libraryw", CAT_RES_SO, 1 },
    { "vm_get_symbol", CAT_RES_SO, 1 },
    { "vm_free_library", CAT_RES_SO, 1 },
    { "vm_reg_sm_callback", CAT_RES_SO, 1 },
    { "vm_sm_load", CAT_RES_SO, 1 },
    { "vm_sm_loadw", CAT_RES_SO, 1 },
    { "vm_sm_unload", CAT_RES_SO, 1 },
    { "vm_sm_get_func_entry", CAT_RES_SO, 1 },
    { "vm_sm_get_filename", CAT_RES_SO, 1 },
    { "vm_sm_get_handle_by_package_name", CAT_RES_SO, 1 },
    { "vm_sm_reg_msg_proc", CAT_RES_SO, 1 },
    { "vm_sm_exit", CAT_RES_SO, 0 },
    { "vm_sm_query_info", CAT_RES_SO, 0 },
    { "vm_sm_reset_sb", CAT_RES_SO, 0 },
    { "vm_sm_set_sb_by_handle", CAT_RES_SO, 0 },
    { "vm_sm_set_sb_by_ptr", CAT_RES_SO, 0 },
    { "vm_sm_set_sb_for_invoker", CAT_RES_SO, 0 },

    // --- CAT_GFX_CORE ---
    { "vm_graphic_get_screen_width", CAT_GFX_CORE, 1 },
    { "vm_graphic_get_screen_height", CAT_GFX_CORE, 1 },
    { "vm_graphic_get_bits_per_pixel", CAT_GFX_CORE, 1 },
    { "vm_graphic_create_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_create_layer_ex", CAT_GFX_CORE, 1 },
    { "vm_graphic_create_layer_cf", CAT_GFX_CORE, 0 },
    { "vm_graphic_create_layer_cf_double", CAT_GFX_CORE, 0 },
    { "vm_graphic_delete_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_active_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_get_layer_buffer", CAT_GFX_CORE, 1 },
    { "vm_graphic_get_layer_position", CAT_GFX_CORE, 1 },
    { "vm_graphic_get_layer_count", CAT_GFX_CORE, 0 },
    { "vm_graphic_clear_layer_bg", CAT_GFX_CORE, 1 },
    { "vm_graphic_flush_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_flush_layer_ex", CAT_GFX_CORE, 1 },
    { "vm_graphic_flush_layer_non_block", CAT_GFX_CORE, 1 },
    { "vm_graphic_flush_layer_non_block_ex", CAT_GFX_CORE, 1 },
    { "vm_graphic_flush_screen", CAT_GFX_CORE, 1 },
    { "vm_graphic_flatten_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_flatten_layer_ex", CAT_GFX_CORE, 1 },
    { "vm_graphic_translate_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_resize_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_rotate_layer", CAT_GFX_CORE, 1 },
    { "vm_graphic_layer_set_trans_color", CAT_GFX_CORE, 1 },
    { "vm_graphic_set_layer_opacity", CAT_GFX_CORE, 1 },
    { "vm_graphic_layer_toggle_double", CAT_GFX_CORE, 0 },
    { "vm_graphic_get_blt_layer_count", CAT_GFX_CORE, 1 },
    { "vm_graphic_set_blt_layer", CAT_GFX_CORE, 0 },
    { "vm_graphic_get_blt_layer", CAT_GFX_CORE, 0 },
    { "vm_graphic_set_alpha_blending_layer", CAT_GFX_CORE, 0 },
    { "vm_graphic_create_canvas", CAT_GFX_CORE, 1 },
    { "vm_graphic_create_canvas_cf", CAT_GFX_CORE, 0 },
    { "vm_graphic_release_canvas", CAT_GFX_CORE, 1 },
    { "vm_graphic_release_canvas_ex", CAT_GFX_CORE, 1 },
    { "vm_graphic_get_canvas_buffer", CAT_GFX_CORE, 1 },
    { "vm_graphic_get_canvas_buffer_size", CAT_GFX_CORE, 1 },
    { "vm_graphic_flatten_canvas", CAT_GFX_CORE, 1 },
    { "vm_graphic_flatten_canvas_ex", CAT_GFX_CORE, 1 },
    { "vm_graphic_canvas_set_trans_color", CAT_GFX_CORE, 1 },
    { "vm_graphic_blt", CAT_GFX_CORE, 1 },
    { "vm_graphic_blt_ex", CAT_GFX_CORE, 1 },
    { "vm_graphic_bitblt", CAT_GFX_CORE, 0 },
    { "vm_graphic_lock", CAT_GFX_CORE, 0 },
    { "vm_graphic_unlock", CAT_GFX_CORE, 0 },
    { "vm_graphic_get_buffer", CAT_GFX_CORE, 0 },
    { "vm_graphic_flush_buffer", CAT_GFX_CORE, 0 },
    { "vm_initialize_screen_buffer", CAT_GFX_CORE, 0 },
    { "vm_finalize_screen_buffer", CAT_GFX_CORE, 0 },
    { "vm_frm_screen_rotate", CAT_GFX_CORE, 0 },
    { "vm_graph_create_custom_buf", CAT_GFX_CORE, 0 },
    { "vm_graph_delete_custom_buf", CAT_GFX_CORE, 0 },
    { "vm_graph_move", CAT_GFX_CORE, 0 },
    { "vm_graph_release_surface", CAT_GFX_CORE, 0 },
    { "vm_dd_active_layer", CAT_GFX_CORE, 0 },
    { "vm_dd_blt_all_cutting_frames", CAT_GFX_CORE, 0 },
    { "vm_dd_clean", CAT_GFX_CORE, 0 },
    { "vm_dd_copy", CAT_GFX_CORE, 0 },
    { "vm_dd_flood_4_regional", CAT_GFX_CORE, 0 },
    { "vm_dd_get_frame_number", CAT_GFX_CORE, 0 },
    { "vm_dd_get_img_property", CAT_GFX_CORE, 0 },
    { "vm_dd_img_flood", CAT_GFX_CORE, 0 },
    { "vm_dd_initialize_clip_rect", CAT_GFX_CORE, 0 },
    { "vm_dd_load_image", CAT_GFX_CORE, 0 },
    { "vm_dd_reset_clip", CAT_GFX_CORE, 0 },
    { "vm_dd_set_clip", CAT_GFX_CORE, 0 },

    // --- CAT_GFX_DRAW ---
    { "vm_graphic_setcolor", CAT_GFX_DRAW, 1 },
    { "vm_graphic_setcolor_argb", CAT_GFX_DRAW, 0 },
    { "vm_graphic_getcolor", CAT_GFX_DRAW, 1 },
    { "vm_graphic_setpen", CAT_GFX_DRAW, 1 },
    { "vm_graphic_getpen", CAT_GFX_DRAW, 1 },
    { "vm_graphic_set_clip", CAT_GFX_DRAW, 1 },
    { "vm_graphic_reset_clip", CAT_GFX_DRAW, 1 },
    { "vm_graphic_set_layer_clip", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_layer_clip", CAT_GFX_DRAW, 1 },
    { "vm_graphic_set_pixel", CAT_GFX_DRAW, 1 },
    { "vm_graphic_set_pixel_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_set_pixel_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_setpixel", CAT_GFX_DRAW, 0 },
    { "vm_graphic_get_pixel", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_pixel_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_line", CAT_GFX_DRAW, 1 },
    { "vm_graphic_line_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_line_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_line_style", CAT_GFX_DRAW, 1 },
    { "vm_graphic_drawline", CAT_GFX_DRAW, 0 },
    { "vm_graphic_rect", CAT_GFX_DRAW, 1 },
    { "vm_graphic_rect_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_rect_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_fill_rect", CAT_GFX_DRAW, 1 },
    { "vm_graphic_fill_rect_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_fill_rect_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_drawrect", CAT_GFX_DRAW, 0 },
    { "vm_graphic_fillrect", CAT_GFX_DRAW, 0 },
    { "vm_graphic_roundrect", CAT_GFX_DRAW, 1 },
    { "vm_graphic_roundrect_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_roundrect_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_fill_roundrect", CAT_GFX_DRAW, 1 },
    { "vm_graphic_fill_roundrect_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_fill_roundrect_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_ellipse", CAT_GFX_DRAW, 1 },
    { "vm_graphic_ellipse_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_ellipse_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_fill_ellipse", CAT_GFX_DRAW, 1 },
    { "vm_graphic_fill_ellipse_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_fill_ellipse_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_polygon", CAT_GFX_DRAW, 1 },
    { "vm_graphic_fill_polygon", CAT_GFX_DRAW, 1 },
    { "vm_graphic_gradient_paint_rect", CAT_GFX_DRAW, 1 },
    { "vm_graphic_load_image", CAT_GFX_DRAW, 1 },
    { "vm_graphic_load_image_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_image_resized", CAT_GFX_DRAW, 1 },
    { "vm_graphic_load_image_resized_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_gif_resized_by_percent", CAT_GFX_DRAW, 1 },
    { "vm_graphic_load_gif_resized_by_percent_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_gif_frame", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_gif_frame_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_gif_frame_resized", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_gif_frame_resized_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_gif_frame_resized_by_percent", CAT_GFX_DRAW, 0 },
    { "vm_graphic_load_gif_frame_resized_by_percent_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_draw_image_from_file", CAT_GFX_DRAW, 1 },
    { "vm_graphic_draw_image_from_memory", CAT_GFX_DRAW, 1 },
    { "vm_graphic_draw_resized_image_from_file", CAT_GFX_DRAW, 1 },
    { "vm_graphic_draw_resized_image_from_memory", CAT_GFX_DRAW, 0 },
    { "vm_graphic_draw_gif_image_from_memory", CAT_GFX_DRAW, 1 },
    { "vm_graphic_draw_resized_gif_image_from_memory", CAT_GFX_DRAW, 0 },
    { "vm_graphic_draw_gif", CAT_GFX_DRAW, 0 },
    { "vm_graphic_draw_abm_text", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_frame_number", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_img_property", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_img_property_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_img_property_from_file", CAT_GFX_DRAW, 0 },
    { "vm_graphic_get_img_buffer", CAT_GFX_DRAW, 0 },
    { "vm_graphic_mirror", CAT_GFX_DRAW, 1 },
    { "vm_graphic_rotate", CAT_GFX_DRAW, 1 },
    { "vm_font_set_font_size", CAT_GFX_DRAW, 1 },
    { "vm_font_set_font_style", CAT_GFX_DRAW, 1 },
    { "vm_graphic_set_font", CAT_GFX_DRAW, 1 },
    { "vm_graphic_textout", CAT_GFX_DRAW, 1 },
    { "vm_graphic_textout_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_textout_by_baseline", CAT_GFX_DRAW, 1 },
    { "vm_graphic_textout_by_baseline_cf", CAT_GFX_DRAW, 0 },
    { "vm_graphic_textout_to_layer", CAT_GFX_DRAW, 1 },
    { "vm_graphic_textout_to_layer_by_baseline", CAT_GFX_DRAW, 1 },
    { "vm_graphic_drawtext", CAT_GFX_DRAW, 0 },
    { "vm_graph_drawtext", CAT_GFX_DRAW, 0 },
    { "vm_graphic_show_truncated_text", CAT_GFX_DRAW, 0 },
    { "vm_graphic_get_string_width", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_string_height", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_string_baseline", CAT_GFX_DRAW, 1 },
    { "vm_get_string_width_height_ex", CAT_GFX_DRAW, 0 },
    { "vm_graphic_get_character_width", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_character_height", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_character_info", CAT_GFX_DRAW, 0 },
    { "vm_graphic_measure_character", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_char_num_in_width", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_char_num_in_width_ex", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_char_height_alllang", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_char_baseline_alllang", CAT_GFX_DRAW, 1 },
    { "vm_graphic_get_highest_char_height_of_all_language", CAT_GFX_DRAW, 1 },
    { "vm_graphic_is_r2l_state", CAT_GFX_DRAW, 1 },
    { "vm_graphic_is_use_vector_font", CAT_GFX_DRAW, 1 },
    { "vm_graphic_show_left_softkey", CAT_GFX_DRAW, 1 },
    { "vm_graphic_show_right_softkey", CAT_GFX_DRAW, 1 },
    { "vm_graphic_show_theme_background", CAT_GFX_DRAW, 1 },

    // --- CAT_UI_INPUT ---
    { "vm_statusbar_get_height", CAT_UI_INPUT, 1 },
    { "vm_statusbar_new_message", CAT_UI_INPUT, 1 },
    { "vm_statusbar_set_image", CAT_UI_INPUT, 1 },
    { "vm_statusbar_set_image_ex", CAT_UI_INPUT, 1 },
    { "vm_graphic_show_status_icon_bar", CAT_UI_INPUT, 1 },
    { "vm_graphic_reset_status_icon_bar", CAT_UI_INPUT, 1 },
    { "vm_graphic_status_icon_bar_hide_callback", CAT_UI_INPUT, 0 },
    { "vm_pmng_apply_to_run_in_fg", CAT_UI_INPUT, 1 },
    { "vm_reg_keyboard_callback", CAT_UI_INPUT, 1 },
    { "vm_reg_pen_callback", CAT_UI_INPUT, 1 },
    { "vm_is_support_keyborad", CAT_UI_INPUT, 1 },
    { "vm_is_support_pen_touch", CAT_UI_INPUT, 1 },
    { "vm_is_finger_touch_version", CAT_UI_INPUT, 1 },
    { "vm_get_keypad_type", CAT_UI_INPUT, 1 },
    { "vm_kbd_is_key_supported", CAT_UI_INPUT, 1 },
    { "vm_kbd_set_mode", CAT_UI_INPUT, 1 },
    { "vm_multi_touch_get_mode", CAT_UI_INPUT, 1 },
    { "vm_multi_touch_set_mode", CAT_UI_INPUT, 1 },
    { "vm_multi_touch_register_proc", CAT_UI_INPUT, 1 },
    { "vm_pen_configure_sampling_period", CAT_UI_INPUT, 1 },
    { "vm_set_touch_feedback", CAT_UI_INPUT, 0 },
    { "vm_input_text", CAT_UI_INPUT, 0 },
    { "vm_input_text2", CAT_UI_INPUT, 1 },
    { "vm_input_text3", CAT_UI_INPUT, 1 },
    { "vm_input_close_screen", CAT_UI_INPUT, 1 },
    { "vm_input_set_editor_title", CAT_UI_INPUT, 1 },
    { "vm_input_move_cursor_to_start", CAT_UI_INPUT, 1 },
    { "vm_input_set_vk_default_enlarge", CAT_UI_INPUT, 1 },
    { "vm_set_app_desired_input_mode", CAT_UI_INPUT, 1 },
    { "vm_editor_create", CAT_UI_INPUT, 1 },
    { "vm_editor_close", CAT_UI_INPUT, 1 },
    { "vm_editor_activate", CAT_UI_INPUT, 1 },
    { "vm_editor_deactivate", CAT_UI_INPUT, 1 },
    { "vm_editor_show", CAT_UI_INPUT, 1 },
    { "vm_editor_show_from_first_line", CAT_UI_INPUT, 1 },
    { "vm_editor_save", CAT_UI_INPUT, 1 },
    { "vm_editor_restore", CAT_UI_INPUT, 1 },
    { "vm_editor_get_active_editor", CAT_UI_INPUT, 1 },
    { "vm_editor_set_text", CAT_UI_INPUT, 1 },
    { "vm_editor_get_text", CAT_UI_INPUT, 1 },
    { "vm_editor_insert_string", CAT_UI_INPUT, 1 },
    { "vm_editor_set_default_text", CAT_UI_INPUT, 1 },
    { "vm_editor_set_cursor_index", CAT_UI_INPUT, 1 },
    { "vm_editor_get_cursor_index", CAT_UI_INPUT, 1 },
    { "vm_editor_set_cursor_color", CAT_UI_INPUT, 1 },
    { "vm_editor_set_text_color", CAT_UI_INPUT, 1 },
    { "vm_editor_set_pos", CAT_UI_INPUT, 1 },
    { "vm_editor_get_pos", CAT_UI_INPUT, 1 },
    { "vm_editor_set_size", CAT_UI_INPUT, 1 },
    { "vm_editor_get_size", CAT_UI_INPUT, 1 },
    { "vm_editor_set_margin", CAT_UI_INPUT, 1 },
    { "vm_editor_get_fit_height", CAT_UI_INPUT, 1 },
    { "vm_editor_get_indicator_height", CAT_UI_INPUT, 1 },
    { "vm_editor_get_softkey_height", CAT_UI_INPUT, 1 },
    { "vm_editor_set_softkey", CAT_UI_INPUT, 1 },
    { "vm_editor_set_IME", CAT_UI_INPUT, 1 },
    { "vm_editor_set_layer_handle", CAT_UI_INPUT, 1 },
    { "vm_editor_get_extra_imui_layer_handler", CAT_UI_INPUT, 1 },
    { "vm_editor_set_imui_background_filler", CAT_UI_INPUT, 1 },
    { "vm_editor_set_bg_image", CAT_UI_INPUT, 1 },
    { "vm_editor_set_bg_border_style", CAT_UI_INPUT, 1 },
    { "vm_editor_set_multiline_text_font", CAT_UI_INPUT, 1 },
    { "vm_editor_get_font_attribute", CAT_UI_INPUT, 1 },
    { "vm_editor_set_update_text_callback", CAT_UI_INPUT, 1 },
    { "vm_editor_set_update_text_with_cursor_rect_callback", CAT_UI_INPUT, 1 },
    { "vm_editor_is_draw_floating_indicator", CAT_UI_INPUT, 1 },
    { "vm_editor_redraw_floating_ui_within_rect", CAT_UI_INPUT, 1 },
    { "vm_editor_redraw_ime_screen", CAT_UI_INPUT, 1 },

    // --- CAT_AUDIO ---
    { "vm_audio_play_file", CAT_AUDIO, 1 },
    { "vm_audio_play_file_ex", CAT_AUDIO, 1 },
    { "vm_audio_play_bytes", CAT_AUDIO, 1 },
    { "vm_audio_play_bytes_no_block", CAT_AUDIO, 1 },
    { "vm_audio_pause", CAT_AUDIO, 1 },
    { "vm_audio_resume", CAT_AUDIO, 1 },
    { "vm_audio_stop", CAT_AUDIO, 1 },
    { "vm_audio_stop_all", CAT_AUDIO, 1 },
    { "vm_audio_get_time", CAT_AUDIO, 1 },
    { "vm_audio_duration", CAT_AUDIO, 1 },
    { "vm_audio_bytes_duration", CAT_AUDIO, 1 },
    { "vm_audio_is_app_playing", CAT_AUDIO, 1 },
    { "vm_audio_is_calling", CAT_AUDIO, 1 },
    { "vm_audio_play_beep", CAT_AUDIO, 1 },
    { "vm_audio_register_interrupt_callback", CAT_AUDIO, 1 },
    { "vm_audio_clear_interrupt_callback", CAT_AUDIO, 1 },
    { "vm_audio_suspend_bg_play", CAT_AUDIO, 1 },
    { "vm_audio_resume_bg_play", CAT_AUDIO, 1 },
    { "vm_audio_terminate_background_play", CAT_AUDIO, 1 },
    { "vm_audio_set_volume_type", CAT_AUDIO, 1 },
    { "vm_audio_mixed_open", CAT_AUDIO, 1 },
    { "vm_audio_mixed_close", CAT_AUDIO, 1 },
    { "vm_audio_mixed_close_all", CAT_AUDIO, 1 },
    { "vm_audio_mixed_play", CAT_AUDIO, 1 },
    { "vm_audio_mixed_pause", CAT_AUDIO, 1 },
    { "vm_audio_mixed_resume", CAT_AUDIO, 1 },
    { "vm_audio_mixed_stop", CAT_AUDIO, 1 },
    { "vm_audio_mixed_get_time", CAT_AUDIO, 1 },
    { "vm_audio_mixed_set_start_time", CAT_AUDIO, 1 },
    { "vm_audio_mixed_set_speedup_mode", CAT_AUDIO, 1 },
    { "vm_audio_pitch_shifting_turn_on", CAT_AUDIO, 1 },
    { "vm_audio_pitch_shifting_turn_off", CAT_AUDIO, 1 },
    { "vm_audio_pitch_shifting_set_level", CAT_AUDIO, 1 },
    { "vm_audio_vocal_removal_turn_on", CAT_AUDIO, 1 },
    { "vm_audio_vocal_removal_turn_off", CAT_AUDIO, 1 },
    { "vm_midi_play", CAT_AUDIO, 1 },
    { "vm_midi_play_ex", CAT_AUDIO, 1 },
    { "vm_midi_play_by_bytes", CAT_AUDIO, 1 },
    { "vm_midi_play_by_bytes_ex", CAT_AUDIO, 1 },
    { "vm_midi_pause", CAT_AUDIO, 1 },
    { "vm_midi_resume", CAT_AUDIO, 1 },
    { "vm_midi_stop", CAT_AUDIO, 1 },
    { "vm_midi_stop_all", CAT_AUDIO, 1 },
    { "vm_midi_get_time", CAT_AUDIO, 1 },
    { "vm_midi_set_type", CAT_AUDIO, 1 },
    { "vm_set_volume", CAT_AUDIO, 1 },
    { "vm_get_volume", CAT_AUDIO, 1 },
    { "vm_set_ringtone", CAT_AUDIO, 1 },
    { "vm_get_key_tone_state", CAT_AUDIO, 1 },
    { "vm_set_key_tone_state", CAT_AUDIO, 1 },
    { "vm_set_key_tone_on", CAT_AUDIO, 1 },
    { "vm_set_key_tone_off", CAT_AUDIO, 1 },
    { "vm_vibrator_on", CAT_AUDIO, 1 },
    { "vm_vibrator_off", CAT_AUDIO, 1 },
    { "vm_vibrator_once", CAT_AUDIO, 1 },
    { "vm_record_start", CAT_AUDIO, 1 },
    { "vm_record_pause", CAT_AUDIO, 1 },
    { "vm_record_resume", CAT_AUDIO, 1 },
    { "vm_record_stop", CAT_AUDIO, 1 },

    // --- CAT_BITSTREAM ---
    { "vm_bitstream_audio_open", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_open_pcm", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_close", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_start", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_stop", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_put_data", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_put_frame", CAT_BITSTREAM, 0 },
    { "vm_bitstream_audio_finished", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_get_buffer_status", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_get_play_time", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_register_interrupt_callback", CAT_BITSTREAM, 1 },
    { "vm_bitstream_audio_clear_interrupt_callback", CAT_BITSTREAM, 1 },

    // --- CAT_VIDEO_CAM ---
    { "vm_video_open_file", CAT_VIDEO_CAM, 1 },
    { "vm_video_open_buffer", CAT_VIDEO_CAM, 1 },
    { "vm_video_close_file", CAT_VIDEO_CAM, 1 },
    { "vm_video_close_buffer", CAT_VIDEO_CAM, 1 },
    { "vm_video_play", CAT_VIDEO_CAM, 1 },
    { "vm_video_pause", CAT_VIDEO_CAM, 1 },
    { "vm_video_resume", CAT_VIDEO_CAM, 1 },
    { "vm_video_stop", CAT_VIDEO_CAM, 1 },
    { "vm_video_get_cur_play_time", CAT_VIDEO_CAM, 1 },
    { "vm_video_seek_and_getframe", CAT_VIDEO_CAM, 1 },
    { "vm_video_snapshot", CAT_VIDEO_CAM, 1 },
    { "vm_video_set_brightness", CAT_VIDEO_CAM, 1 },
    { "vm_video_set_contrast", CAT_VIDEO_CAM, 1 },
    { "vm_video_play_by_filepath", CAT_VIDEO_CAM, 1 },
    { "vm_video_play_by_filepath_with_flag", CAT_VIDEO_CAM, 1 },
    { "vm_video_is_support_rtsp_link_play", CAT_VIDEO_CAM, 1 },
    { "vm_video_is_support_sdp_file_play", CAT_VIDEO_CAM, 1 },
    { "vm_video_play_stream_from_rtsp_link", CAT_VIDEO_CAM, 1 },
    { "vm_video_play_stream_from_sdp_file", CAT_VIDEO_CAM, 1 },
    { "vm_is_support_camera_sensor", CAT_VIDEO_CAM, 1 },
    { "vm_camera_startup", CAT_VIDEO_CAM, 1 },
    { "vm_create_camera_instance", CAT_VIDEO_CAM, 1 },
    { "vm_release_camera_instance", CAT_VIDEO_CAM, 1 },
    { "vm_get_camera_status", CAT_VIDEO_CAM, 1 },
    { "vm_camera_register_notify", CAT_VIDEO_CAM, 1 },
    { "vm_camera_register_rotation_callback", CAT_VIDEO_CAM, 1 },
    { "vm_camera_preview_start", CAT_VIDEO_CAM, 1 },
    { "vm_camera_preview_stop", CAT_VIDEO_CAM, 1 },
    { "vm_camera_capture", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_capture_data", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_capture_file", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_frame", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_raw_data_frame", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_default_parameter", CAT_VIDEO_CAM, 1 },
    { "vm_camera_update_parameter", CAT_VIDEO_CAM, 1 },
    { "vm_camera_update_para_image_size", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_focus_zone", CAT_VIDEO_CAM, 1 },
    { "vm_camera_start_autofocus_process", CAT_VIDEO_CAM, 1 },
    { "vm_camera_stop_autofocus_process", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_main_camera_id", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_sub_camera_id", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_camera_id", CAT_VIDEO_CAM, 1 },
    { "vm_camera_is_horizontal_sensor", CAT_VIDEO_CAM, 1 },
    { "vm_camera_is_support_dual_camera", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_support_capture_size", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_max_capture_size", CAT_VIDEO_CAM, 0 },
    { "vm_camera_get_support_preview_size", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_capture_size", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_preview_size", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_preview_fps", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_capture_rotation", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_capture_disable_jaia", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_auto_detect_mode", CAT_VIDEO_CAM, 1 },
    { "vm_camera_set_lcd_update", CAT_VIDEO_CAM, 1 },
    { "vm_camera_enable_osd_layer", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_osd_layer_handle", CAT_VIDEO_CAM, 1 },
    { "vm_camera_get_osd_layer_buffer", CAT_VIDEO_CAM, 1 },
    { "vm_camera_rotate_osd_layer", CAT_VIDEO_CAM, 1 },

    // --- CAT_TIMER_SENSOR ---
    { "vm_create_timer", CAT_TIMER_SENSOR, 1 },
    { "vm_delete_timer", CAT_TIMER_SENSOR, 1 },
    { "vm_create_timer_ex", CAT_TIMER_SENSOR, 1 },
    { "vm_delete_timer_ex", CAT_TIMER_SENSOR, 1 },
    { "vm_is_support_gsensor", CAT_TIMER_SENSOR, 1 },
    { "vm_srv_sensor_is_available", CAT_TIMER_SENSOR, 1 },
    { "vm_srv_sensor_start_listen", CAT_TIMER_SENSOR, 1 },
    { "vm_srv_sensor_stop_listen", CAT_TIMER_SENSOR, 1 },
    { "vm_srv_sensor_enable_mode", CAT_TIMER_SENSOR, 1 },
    { "vm_srv_sensor_disable_mode", CAT_TIMER_SENSOR, 1 },
    { "vm_srv_sensor_acc_data_rigister_cb", CAT_TIMER_SENSOR, 0 },
    { "vm_srv_sensor_hr_data_rigister_cb", CAT_TIMER_SENSOR, 0 },
    { "vm_idle_swatch_pedometer_register_callback", CAT_TIMER_SENSOR, 0 },

    // --- CAT_BT_CM ---
    { "vm_btcm_init", CAT_BT_CM, 1 },
    { "vm_btcm_exit", CAT_BT_CM, 1 },
    { "vm_btcm_switch_on", CAT_BT_CM, 1 },
    { "vm_btcm_switch_off", CAT_BT_CM, 1 },
    { "vm_btcm_get_power_status", CAT_BT_CM, 1 },
    { "vm_btcm_search", CAT_BT_CM, 1 },
    { "vm_btcm_search_abort", CAT_BT_CM, 1 },
    { "vm_btcm_set_host_name", CAT_BT_CM, 1 },
    { "vm_btcm_get_host_dev_info", CAT_BT_CM, 1 },
    { "vm_btcm_get_dev_num", CAT_BT_CM, 1 },
    { "vm_btcm_get_dev_info_by_index", CAT_BT_CM, 1 },
    { "vm_btcm_srv_get_visibility", CAT_BT_CM, 1 },
    { "vm_btcm_srv_set_visibility", CAT_BT_CM, 1 },
    { "vm_bt_noti_check_channel_valid", CAT_BT_CM, 0 },
    { "vm_bt_noti_get_bt_device_addr", CAT_BT_CM, 0 },
    { "vm_srv_bt_noti_check_connection", CAT_BT_CM, 0 },
    { "vm_srv_bt_noti_register_callback", CAT_BT_CM, 0 },
    { "vm_srv_bt_noti_send_cmd_ext", CAT_BT_CM, 0 },
    { "vm_srv_bt_noti_send_ex", CAT_BT_CM, 0 },

    // --- CAT_BT_SPP ---
    { "vm_btspp_open", CAT_BT_SPP, 1 },
    { "vm_btspp_close", CAT_BT_SPP, 1 },
    { "vm_btspp_bind", CAT_BT_SPP, 1 },
    { "vm_btspp_connect", CAT_BT_SPP, 1 },
    { "vm_btspp_connect_ex", CAT_BT_SPP, 1 },
    { "vm_btspp_disconnect", CAT_BT_SPP, 1 },
    { "vm_btspp_accept", CAT_BT_SPP, 1 },
    { "vm_btspp_reject", CAT_BT_SPP, 1 },
    { "vm_btspp_read", CAT_BT_SPP, 1 },
    { "vm_btspp_write", CAT_BT_SPP, 1 },
    { "vm_btspp_get_dev_addr", CAT_BT_SPP, 1 },
    { "vm_btspp_get_min_buf_size", CAT_BT_SPP, 1 },
    { "vm_btspp_set_security_level", CAT_BT_SPP, 1 },
    { "vm_btspp_set_service_name", CAT_BT_SPP, 1 },

    // --- CAT_SIM_TEL ---
    { "vm_get_imei", CAT_SIM_TEL, 1 },
    { "vm_get_imei_ext", CAT_SIM_TEL, 1 },
    { "vm_get_imsi", CAT_SIM_TEL, 1 },
    { "vm_get_operator", CAT_SIM_TEL, 1 },
    { "vm_query_operator_code", CAT_SIM_TEL, 1 },
    { "vm_nw_info_get_nw_plmn", CAT_SIM_TEL, 1 },
    { "vm_get_sim_card_status", CAT_SIM_TEL, 1 },
    { "vm_has_sim_card", CAT_SIM_TEL, 1 },
    { "vm_set_active_sim_card", CAT_SIM_TEL, 1 },
    { "vm_sim_card_count", CAT_SIM_TEL, 1 },
    { "vm_sim_max_card_count", CAT_SIM_TEL, 1 },
    { "vm_sim_get_active_sim_card", CAT_SIM_TEL, 1 },
    { "vm_sim_get_prefer_sim_card", CAT_SIM_TEL, 1 },
    { "vm_sim_get_home_plmn", CAT_SIM_TEL, 1 },
    { "vm_sim_get_iccid", CAT_SIM_TEL, 1 },
    { "vm_sim_cphs_get_msisdn_number", CAT_SIM_TEL, 1 },
    { "vm_callout", CAT_SIM_TEL, 1 },
    { "vm_callout_ex", CAT_SIM_TEL, 1 },
    { "vm_dialer_launch", CAT_SIM_TEL, 1 },
    { "vm_send_sms", CAT_SIM_TEL, 1 },
    { "vm_cancel_send_sms", CAT_SIM_TEL, 1 },
    { "vm_open_wap_url", CAT_SIM_TEL, 1 },
    { "vm_start_native_browser", CAT_SIM_TEL, 1 },
    { "vm_startup_email", CAT_SIM_TEL, 1 },
    { "vm_uriagent_uri_request", CAT_SIM_TEL, 1 },

    // --- CAT_SMS_MMS_PHB ---
    { "vm_sms_add_msg", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_delete_msg", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_delete_msg_forpay", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_delete_msg_list", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_read_msg", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_get_box_size", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_get_msg_id", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_get_msg_id_list", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_get_sc_address", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_get_sc_address_syn", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_launch", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_set_interrupt_event_handler", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_clear_interrupt_event_handler", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_set_interrupt_event_handler_forpay", CAT_SMS_MMS_PHB, 1 },
    { "vm_sms_clear_interrupt_event_handler_forpay", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_send_mms", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_cancel_send_mms", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_download", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_cancel_download", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_delete", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_launch", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_set_interrupt_event_handler", CAT_SMS_MMS_PHB, 1 },
    { "vm_mms_clear_interrupt_event_handler", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_add_contact", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_update_contact", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_delete_contact", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_contact", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_contact_syn", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_search_contact", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_search_contact_list", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_search_contact_syn", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_total_contacts", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_used_contacts", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_used_contacts_count", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_group_list", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_group_list_count", CAT_SMS_MMS_PHB, 1 },
    { "vm_phb_get_group_name_by_id", CAT_SMS_MMS_PHB, 1 },

    // --- CAT_GPS_CELL ---
    { "vm_gps_open", CAT_GPS_CELL, 1 },
    { "vm_gps_close", CAT_GPS_CELL, 1 },
    { "vm_gps_get_gga_data", CAT_GPS_CELL, 1 },
    { "vm_gps_get_gll_data", CAT_GPS_CELL, 1 },
    { "vm_gps_get_gsa_data", CAT_GPS_CELL, 1 },
    { "vm_gps_get_gsv_data", CAT_GPS_CELL, 1 },
    { "vm_gps_get_rmc_data", CAT_GPS_CELL, 1 },
    { "vm_gps_get_vtg_data", CAT_GPS_CELL, 1 },
    { "vm_cell_open", CAT_GPS_CELL, 1 },
    { "vm_cell_close", CAT_GPS_CELL, 1 },
    { "vm_cell_get_cur_cell_info", CAT_GPS_CELL, 1 },
    { "vm_cell_get_nbr_cell_info", CAT_GPS_CELL, 1 },
    { "vm_cell_get_nbr_num", CAT_GPS_CELL, 1 },

    // --- CAT_NET_SOC ---
    { "vm_socket", CAT_NET_SOC, 1 },
    { "vm_socket_ex", CAT_NET_SOC, 1 },
    { "vm_bind", CAT_NET_SOC, 1 },
    { "vm_listen", CAT_NET_SOC, 1 },
    { "vm_accept", CAT_NET_SOC, 1 },
    { "vm_connect", CAT_NET_SOC, 0 },
    { "vm_send", CAT_NET_SOC, 0 },
    { "vm_sendto", CAT_NET_SOC, 1 },
    { "vm_recv", CAT_NET_SOC, 1 },
    { "vm_recvfrom", CAT_NET_SOC, 1 },
    { "vm_select", CAT_NET_SOC, 1 },
    { "vm_shutdown", CAT_NET_SOC, 1 },
    { "vm_closesocket", CAT_NET_SOC, 1 },
    { "vm_getsockopt", CAT_NET_SOC, 1 },
    { "vm_setsockopt", CAT_NET_SOC, 1 },
    { "vm_getpeername", CAT_NET_SOC, 1 },
    { "vm_getsockname", CAT_NET_SOC, 1 },
    { "vm_htonl", CAT_NET_SOC, 1 },
    { "vm_htons", CAT_NET_SOC, 1 },
    { "vm_inet_addr", CAT_NET_SOC, 1 },
    { "vm_inet_ntoa", CAT_NET_SOC, 1 },
    { "vm_inet_ntop", CAT_NET_SOC, 1 },
    { "vm_inet_pton", CAT_NET_SOC, 1 },
    { "vm_soc_get_host_by_name", CAT_NET_SOC, 1 },
    { "vm_soc_gethostbynamev6", CAT_NET_SOC, 1 },
    { "vm_soc_getaddrinfo", CAT_NET_SOC, 1 },
    { "vm_soc_get_account_localip", CAT_NET_SOC, 1 },
    { "vm_soc_get_account_localipv6", CAT_NET_SOC, 1 },
    { "vm_soc_get_last_error", CAT_NET_SOC, 1 },
    { "vm_tcp_connect", CAT_NET_SOC, 1 },
    { "vm_tcp_read", CAT_NET_SOC, 1 },
    { "vm_tcp_write", CAT_NET_SOC, 1 },
    { "vm_tcp_close", CAT_NET_SOC, 1 },
    { "vm_udp_create", CAT_NET_SOC, 1 },
    { "vm_udp_sendto", CAT_NET_SOC, 1 },
    { "vm_udp_recvfrom", CAT_NET_SOC, 1 },
    { "vm_udp_close", CAT_NET_SOC, 1 },
    { "vm_bearer_open", CAT_NET_SOC, 1 },
    { "vm_bearer_open_ex", CAT_NET_SOC, 1 },
    { "vm_bearer_close", CAT_NET_SOC, 1 },
    { "vm_cbm_hold_bearer", CAT_NET_SOC, 1 },
    { "vm_cbm_release_bearer", CAT_NET_SOC, 1 },
    { "vm_dtacct_select", CAT_NET_SOC, 1 },
    { "vm_dtacct_set", CAT_NET_SOC, 1 },
    { "vm_get_apn_info", CAT_NET_SOC, 1 },
    { "vm_get_cust_apn_info", CAT_NET_SOC, 1 },
    { "vm_set_cust_apn_info", CAT_NET_SOC, 1 },
    { "vm_get_default_apn_info", CAT_NET_SOC, 1 },
    { "vm_get_encoded_dtacct_id", CAT_NET_SOC, 1 },
    { "vm_srv_nw_info_get_protocol", CAT_NET_SOC, 1 },
    { "vm_is_support_wifi", CAT_NET_SOC, 1 },
    { "vm_wifi_is_connected", CAT_NET_SOC, 1 },
    { "vm_wlan_loc_search", CAT_NET_SOC, 1 },
    { "vm_wlan_loc_search_abort", CAT_NET_SOC, 1 },
    { "vm_wlan_loc_get_connected_info", CAT_NET_SOC, 1 },
    { "vm_wlan_perfer", CAT_NET_SOC, 1 },

    // --- CAT_HTTP_SSL ---
    { "vm_http_fetch_handle", CAT_HTTP_SSL, 1 },
    { "vm_http_free_handle", CAT_HTTP_SSL, 1 },
    { "vm_http_get_current_handle", CAT_HTTP_SSL, 1 },
    { "vm_http_set_current_handle", CAT_HTTP_SSL, 1 },
    { "vm_http_set_url", CAT_HTTP_SSL, 1 },
    { "vm_http_add_header", CAT_HTTP_SSL, 1 },
    { "vm_http_set_body", CAT_HTTP_SSL, 1 },
    { "vm_http_request", CAT_HTTP_SSL, 1 },
    { "vm_http_reg_sender", CAT_HTTP_SSL, 1 },
    { "vm_http_reg_receiver", CAT_HTTP_SSL, 1 },
    { "vm_http_send_data", CAT_HTTP_SSL, 1 },
    { "vm_http_recv_data", CAT_HTTP_SSL, 1 },
    { "vm_asyn_http_req", CAT_HTTP_SSL, 1 },
    { "vm_get_asyn_http_req_handle", CAT_HTTP_SSL, 1 },
    { "vm_cancel_asyn_http_req", CAT_HTTP_SSL, 1 },
    { "vm_cancel_all_http_sessions", CAT_HTTP_SSL, 1 },
    { "vm_enable_proxy", CAT_HTTP_SSL, 1 },
    { "vm_reg_http_notification", CAT_HTTP_SSL, 1 },
    { "get_http_head", CAT_HTTP_SSL, 1 },
    { "get_http_head_by_index", CAT_HTTP_SSL, 1 },
    { "get_http_head_number", CAT_HTTP_SSL, 1 },
    { "vm_url_encode_gb2312", CAT_HTTP_SSL, 1 },
    { "vm_url_decode_gb2312", CAT_HTTP_SSL, 1 },
    { "vm_da_display_download_list", CAT_HTTP_SSL, 1 },
    { "vm_da_http_start_download", CAT_HTTP_SSL, 1 },
    { "vm_da_http_dl_operation", CAT_HTTP_SSL, 1 },
    { "vm_https_is_supported", CAT_HTTP_SSL, 1 },
    { "vm_https_register_wps_cntxt_and_callback", CAT_HTTP_SSL, 1 },
    { "vm_https_send_set_channel_req", CAT_HTTP_SSL, 1 },
    { "vm_https_send_unset_channel_req", CAT_HTTP_SSL, 1 },
    { "vm_https_send_req", CAT_HTTP_SSL, 1 },
    { "vm_https_send_req_ext", CAT_HTTP_SSL, 1 },
    { "vm_https_send_post_content_res", CAT_HTTP_SSL, 1 },
    { "vm_https_send_read_content_req", CAT_HTTP_SSL, 1 },
    { "vm_https_send_cancel_req", CAT_HTTP_SSL, 1 },
    { "vm_ssl_is_support", CAT_HTTP_SSL, 0 },
    { "vm_ssl_connect", CAT_HTTP_SSL, 0 },
    { "vm_ssl_close", CAT_HTTP_SSL, 0 },
    { "vm_ssl_read", CAT_HTTP_SSL, 0 },
    { "vm_ssl_write", CAT_HTTP_SSL, 0 },
    { "vm_ssl_get_verify_result", CAT_HTTP_SSL, 0 },
    { "vm_ssl_load_ca_chain_cert", CAT_HTTP_SSL, 0 },
    { "vm_ssl_base64_encode", CAT_HTTP_SSL, 0 },
    { "vm_ssl_base64_decode", CAT_HTTP_SSL, 0 },
    { "vm_ssl_sha1_hmac", CAT_HTTP_SSL, 0 },
    { "vm_pn_get_global_setting", CAT_HTTP_SSL, 1 },
    { "vm_pn_is_support", CAT_HTTP_SSL, 0 },
    { "vm_pn_reg", CAT_HTTP_SSL, 0 },
    { "vm_pn_dereg", CAT_HTTP_SSL, 0 },
    { "vm_pn_query", CAT_HTTP_SSL, 0 },
    { "vm_pn_get_object", CAT_HTTP_SSL, 0 },
    { "vm_pn_get_mps_info", CAT_HTTP_SSL, 0 },
    { "vm_pn_get_mps_info_ex", CAT_HTTP_SSL, 0 },
    { "vm_pn_set_badge", CAT_HTTP_SSL, 0 },
    { "vm_pn_set_notify_style", CAT_HTTP_SSL, 0 },
    { "vm_sso_add_account", CAT_HTTP_SSL, 0 },
    { "vm_sso_del_account", CAT_HTTP_SSL, 0 },
    { "vm_sso_cancel", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_account", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_account_count", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_account_name", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_accounts", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_credentials", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_provider", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_provider_count", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_provider_icon", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_provider_name", CAT_HTTP_SSL, 0 },
    { "vm_sso_get_providers", CAT_HTTP_SSL, 0 },
    { "vm_sso_login_account", CAT_HTTP_SSL, 0 },
    { "vm_sso_logout_account", CAT_HTTP_SSL, 0 },
    { "vm_sso_refresh_credentials", CAT_HTTP_SSL, 0 },

    // --- CAT_SEC_XML_UART ---
    { "vm_che_init", CAT_SEC_XML_UART, 1 },
    { "vm_che_deinit", CAT_SEC_XML_UART, 1 },
    { "vm_che_key_action", CAT_SEC_XML_UART, 1 },
    { "vm_che_set_iv", CAT_SEC_XML_UART, 1 },
    { "vm_che_process", CAT_SEC_XML_UART, 1 },
    { "vm_che_rsa_private_decrypt", CAT_SEC_XML_UART, 1 },
    { "vm_che_rsa_private_encrypt", CAT_SEC_XML_UART, 1 },
    { "vm_che_rsa_public_decrypt", CAT_SEC_XML_UART, 1 },
    { "vm_che_rsa_public_encrypt", CAT_SEC_XML_UART, 1 },
    { "vm_des_set_key", CAT_SEC_XML_UART, 1 },
    { "vm_des_reset_key", CAT_SEC_XML_UART, 1 },
    { "vm_des_encrypt", CAT_SEC_XML_UART, 1 },
    { "vm_des_decrypt", CAT_SEC_XML_UART, 1 },
    { "vm_check_md5", CAT_SEC_XML_UART, 0 },
    { "vm_xml_new_parser", CAT_SEC_XML_UART, 1 },
    { "vm_xml_parse", CAT_SEC_XML_UART, 1 },
    { "vm_xml_get_error", CAT_SEC_XML_UART, 1 },
    { "vm_xml_set_element_handlers", CAT_SEC_XML_UART, 1 },
    { "vm_xml_set_data_handler", CAT_SEC_XML_UART, 1 },
    { "vm_xml_set_doctype_handlers", CAT_SEC_XML_UART, 1 },
    { "vm_uart_open", CAT_SEC_XML_UART, 0 },
    { "vm_uart_close", CAT_SEC_XML_UART, 0 },
    { "vm_read_from_uart", CAT_SEC_XML_UART, 0 },
    { "vm_write_to_uart", CAT_SEC_XML_UART, 0 }
};

#define API_COUNT ((int)(sizeof(g_apis) / sizeof(g_apis[0])))

// ============================================================================
// MODULE 3: Application State & Help Articles
// ============================================================================
enum CatStatus { ST_UNSUP = 0, ST_PARTIAL, ST_SUP };
enum CatFilter { CFILT_ALL = 0, CFILT_SUP, CFILT_PART, CFILT_UNSUP, CFILT_COUNT };
static const char* CAT_FILTER_NAMES[CFILT_COUNT] = { "All", "Sup", "Part", "No" };

enum CatSort { CSORT_DEFAULT = 0, CSORT_SCORE, CSORT_NAME, CSORT_COUNT };
static const char* CAT_SORT_NAMES[CSORT_COUNT] = { "Default", "Score %", "Name (A-Z)" };

enum ApiFilter { AFILT_ALL = 0, AFILT_SUP, AFILT_UNSUP, AFILT_COUNT };
static const char* API_FILTER_NAMES[AFILT_COUNT] = { "All", "Supported", "Unsupported" };

struct CategoryStat {
    int total;
    int supported;
    CatStatus status;
};

struct TextReaderState {
    int topic_idx;
    int scroll_line;
    int total_lines;
    VMWCHAR lines[MAX_HELP_LINES][TEXT_LINE_STRIDE];
};

enum AppUIMode {
    MODE_CATEGORIES = 0,
    MODE_CAT_DETAIL,
    MODE_API_INFO,
    MODE_MENU,
    MODE_SETTINGS_MENU,
    MODE_THEME_SELECT,
    MODE_SORT_SELECT,
    MODE_HELP_INDEX,
    MODE_HELP_READER,
    MODE_POPUP_CONFIRM_EXIT,
    MODE_POPUP_ABOUT,
    MODE_POPUP_NOTICE
};

#define MENU_ITEM_COUNT          6
#define SETTINGS_MENU_ITEM_COUNT 3
#define HELP_TOPIC_COUNT         4

struct HelpArticle { const char* title; const char* body; };

static const HelpArticle g_help_articles[HELP_TOPIC_COUNT] = {
    {
        "1. How API Check Works",
        "At startup, this app resolves every MRE C API symbol via {vm_get_sym_entry()}.\n\n- {00000000:} Symbol not exported by firmware ({Unsupported}).\n- {Non-zero addr:} Symbol resolved ({Supported}).\n\nEach category is scored as:\n- {[OK] Supported:} All APIs present.\n- {[~] Partial:} Some APIs present.\n- {[NO] Unsupported:} 0 APIs present."
    },
    {
        "2. Categories & Dock",
        "The bottom dock shows your overall firmware score ({Total Supported / Total APIs}) and how many categories are {[OK]}, {[~] Partial}, and {[NO]}.\n\n- {OK / Tap Selected:} Inspect every API inside a category.\n- {Left:} Sort categories ({Default}, {Score %}, {Name}).\n- {Right:} Cycle filter ({All}, {Sup}, {Part}, {No}).\n- {0-9:} Jump to category #."
    },
    {
        "3. Category & Export",
        "Inside a category:\n- {[+]} Green = Supported (shows hex address).\n- {[-]} Dim = Unsupported ({00000000}).\n- {OK:} Open full API detail sheet.\n- {LSK:} Filter ({All} / {Supported} / {Unsupported}).\n\nUse {Options > Export TXT Report} to write {api_report.txt} in the same folder as the .vxp app."
    },
    {
        "4. Touch & Settings",
        "- {Lists:} Drag vertically to scroll, tap to select, tap selected row to open. Tap scrollbar to page.\n- {Header:} Tap left half to Sort, right half to Filter.\n- {Dock:} Tap bottom summary bar to Rescan.\n- {Settings:} Choose from 7 color themes, toggle top-right Clock, or toggle Keep Screen On."
    }
};

struct AppContext {
    VMINT layer_hdl;
    int screen_w, screen_h, font_h;
    int header_h, footer_h, dock_h;

    AppUIMode ui_mode;
    AppUIMode return_mode;
    int return_cursor;

    int cur_theme;
    bool show_clock;
    bool keep_screen_on;

    VMUINT32 api_addrs[API_COUNT];
    CategoryStat cat_stats[CAT_COUNT];
    int total_supported;
    int cat_ok_cnt, cat_part_cnt, cat_no_cnt;

    CatFilter cat_filter;
    CatSort cat_sort;
    int vis_cats[CAT_COUNT];
    int vis_cat_count;
    int cat_cursor, cat_scroll;

    int active_cat;
    ApiFilter api_filter;
    int vis_apis[API_COUNT];
    int vis_api_count;
    int api_cursor, api_scroll;
    int active_api_idx;

    VMWCHAR app_dir[260];
    TextReaderState* reader;

    char numeric_buf[8];
    int numeric_len;
    VMINT numeric_timer;

    int sel_char_offset;
    int scroll_tick_counter;
    int clock_tick_counter;
    VMINT engine_timer;

    int menu_cursor, menu_scroll;

    int pen_down_x, pen_down_y, pen_last_y;
    bool pen_moved;

    char notice_title[32];
    char notice_line1[64];
    char notice_line2[64];
    char notice_line3[64];
};

static AppContext g_app;

static void trigger_repaint();
static void set_ui_mode(AppUIMode mode);
static void set_ui_mode_with_cursor(AppUIMode mode, int cursor);

// ============================================================================
// MODULE 4: Safe String & Rich-Text Rendering Engine
// ============================================================================
static void safe_ascii_to_ucs2(VMWSTR dst, int max_chars, const char* src) {
    if (!dst || max_chars <= 0) return;
    int i = 0;
    if (src) {
        while (src[i] && i < max_chars - 1) { dst[i] = (VMWCHAR)(unsigned char)src[i]; i++; }
    }
    dst[i] = 0;
}

static void safe_wstrncpy_zero(VMWSTR dst, const VMWCHAR* src, int max_chars) {
    if (!dst || max_chars <= 0) return;
    if (!src) { dst[0] = 0; return; }
    int i = 0;
    while (src[i] && i < max_chars - 1) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void safe_wstrncat_zero(VMWSTR dst, const VMWCHAR* src, int max_chars) {
    if (!dst || !src || max_chars <= 0) return;
    int dlen = vm_wstrlen(dst), i = 0;
    while (src[i] && (dlen + i) < max_chars - 1) { dst[dlen + i] = src[i]; i++; }
    dst[dlen + i] = 0;
}

static void extract_dir_from_path(const VMWCHAR* full_path, VMWCHAR* out_dir, int max_chars) {
    safe_wstrncpy_zero(out_dir, full_path, max_chars);
    int len = vm_wstrlen(out_dir);
    int last_sep = -1;
    for (int i = len - 1; i >= 0; i--) {
        if (out_dir[i] == '\\' || out_dir[i] == '/') { last_sep = i; break; }
    }
    if (last_sep >= 0) out_dir[last_sep] = 0;
    else out_dir[0] = 0;
}

static int str_icmp_ascii(const char* a, const char* b) {
    while (*a && *b) {
        char c1 = *a, c2 = *b;
        if (c1 >= 'A' && c1 <= 'Z') c1 += ('a' - 'A');
        if (c2 >= 'A' && c2 <= 'Z') c2 += ('a' - 'A');
        if (c1 != c2) return (int)(unsigned char)c1 - (int)(unsigned char)c2;
        a++; b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

static void utf8_to_ucs2(const VMUINT8* src, int byte_len, VMWCHAR* dst, int max_chars) {
    if (!dst || max_chars <= 0) return;
    int out = 0, i = 0;
    while (i < byte_len && src[i] != 0 && out < max_chars - 1) {
        VMUINT8 b0 = src[i];
        if (b0 < 0x80) { dst[out++] = (VMWCHAR)b0; i++; }
        else if ((b0 & 0xE0) == 0xC0 && i + 1 < byte_len) {
            dst[out++] = (VMWCHAR)(((VMUINT16)(b0 & 0x1F) << 6) | (src[i + 1] & 0x3F)); i += 2;
        } else if ((b0 & 0xF0) == 0xE0 && i + 2 < byte_len) {
            dst[out++] = (VMWCHAR)(((VMUINT16)(b0 & 0x0F) << 12) | ((VMUINT16)(src[i + 1] & 0x3F) << 6) | (src[i + 2] & 0x3F)); i += 3;
        } else { dst[out++] = (VMWCHAR)b0; i++; }
    }
    dst[out] = 0;
}

static void utf8_markup_to_ucs2(const char* utf8_src, VMWCHAR* dst, int max_chars, bool parse_braces) {
    utf8_to_ucs2((const VMUINT8*)utf8_src, (int)strlen(utf8_src), dst, max_chars);
    if (!parse_braces) return;
    for (int i = 0; dst[i] != 0; i++) {
        if (dst[i] == '{') dst[i] = STYLE_HL_ON;
        else if (dst[i] == '}') dst[i] = STYLE_HL_OFF;
    }
}

static int measure_styled_width(const VMWCHAR* s, int len) {
    VMWCHAR vis[TEXT_LINE_STRIDE];
    int n = 0;
    for (int i = 0; i < len && s[i] != 0 && n < TEXT_LINE_STRIDE - 1; i++) {
        if (s[i] != STYLE_HL_ON && s[i] != STYLE_HL_OFF) vis[n++] = s[i];
    }
    vis[n] = 0;
    return (n > 0) ? vm_graphic_get_string_width(vis) : 0;
}

static void draw_styled_ucs2_line(int x, int y, const VMWCHAR* line, vm_graphic_color normal_col, vm_graphic_color hl_col) {
    if (!line || !line[0]) return;
    int cur_x = x, i = 0;
    bool hl = false;
    while (line[i] != 0) {
        if (line[i] == STYLE_HL_ON) { hl = true; i++; continue; }
        if (line[i] == STYLE_HL_OFF) { hl = false; i++; continue; }
        VMWCHAR seg[TEXT_LINE_STRIDE];
        int sn = 0;
        while (line[i] != 0 && line[i] != STYLE_HL_ON && line[i] != STYLE_HL_OFF && sn < TEXT_LINE_STRIDE - 1) {
            seg[sn++] = line[i++];
        }
        seg[sn] = 0;
        if (sn > 0) {
            vm_graphic_color c = hl ? hl_col : normal_col;
            vm_graphic_setcolor(&c);
            vm_graphic_textout_to_layer(g_app.layer_hdl, cur_x, y, seg, sn);
            cur_x += vm_graphic_get_string_width(seg);
        }
    }
}

static int wrap_rich_text(const VMWCHAR* src, int max_w_px, int max_lines, VMWCHAR* out_buf, int line_stride) {
    if (!src || !out_buf || max_w_px <= 10 || max_lines <= 0 || line_stride < 8) return 0;

    int total_len = vm_wstrlen((VMWSTR)src);
    int cur_pos = 0, line_count = 0;
    bool hl_active = false;

    while (cur_pos < total_len && line_count < max_lines) {
        VMWCHAR* out_line = out_buf + line_count * line_stride;
        if (src[cur_pos] == '\n') { out_line[0] = 0; line_count++; cur_pos++; continue; }

        while (cur_pos < total_len && (src[cur_pos] == ' ' || src[cur_pos] == STYLE_HL_ON || src[cur_pos] == STYLE_HL_OFF)) {
            if (src[cur_pos] == STYLE_HL_ON) hl_active = true;
            else if (src[cur_pos] == STYLE_HL_OFF) hl_active = false;
            cur_pos++;
        }
        if (cur_pos >= total_len) break;
        if (src[cur_pos] == '\n') { out_line[0] = 0; line_count++; cur_pos++; continue; }

        int end_pos = cur_pos, last_space = -1, vis_chars = 0;
        bool hit_hard_break = false;

        while (end_pos < total_len && (end_pos - cur_pos) < line_stride - 6) {
            VMWCHAR ch = src[end_pos];
            if (ch == '\n') { hit_hard_break = true; break; }
            if (ch == STYLE_HL_ON || ch == STYLE_HL_OFF) { end_pos++; continue; }
            if (measure_styled_width(src + cur_pos, end_pos - cur_pos + 1) > max_w_px) break;
            if (ch == ' ') last_space = end_pos;
            vis_chars++;
            end_pos++;
        }

        int break_pos = end_pos;
        if (!hit_hard_break && end_pos < total_len && (end_pos - cur_pos) < line_stride - 6) {
            if (last_space > cur_pos) break_pos = last_space;
            else if (vis_chars == 0 && end_pos == cur_pos) break_pos = cur_pos + 1;
        }

        int k = 0;
        if (hl_active && k < line_stride - 2) out_line[k++] = STYLE_HL_ON;
        for (int p = cur_pos; p < break_pos && k < line_stride - 2; p++) {
            out_line[k++] = src[p];
            if (src[p] == STYLE_HL_ON) hl_active = true;
            else if (src[p] == STYLE_HL_OFF) hl_active = false;
        }
        if (hl_active && k < line_stride - 1) out_line[k++] = STYLE_HL_OFF;
        out_line[k] = 0;
        line_count++;

        cur_pos = break_pos;
        while (cur_pos < total_len && src[cur_pos] == ' ') cur_pos++;
        if (cur_pos < total_len && src[cur_pos] == '\n') cur_pos++;
    }
    return line_count;
}

// ============================================================================
// MODULE 5: API Scanner, Filtering, Sorting & Export
// ============================================================================
static void rebuild_visible_categories() {
    g_app.vis_cat_count = 0;
    for (int i = 0; i < CAT_COUNT; i++) {
        CatStatus st = g_app.cat_stats[i].status;
        if (g_app.cat_filter == CFILT_SUP && st != ST_SUP) continue;
        if (g_app.cat_filter == CFILT_PART && st != ST_PARTIAL) continue;
        if (g_app.cat_filter == CFILT_UNSUP && st != ST_UNSUP) continue;
        g_app.vis_cats[g_app.vis_cat_count++] = i;
    }

    for (int i = 1; i < g_app.vis_cat_count; i++) {
        int key = g_app.vis_cats[i], j = i - 1;
        while (j >= 0) {
            int cur = g_app.vis_cats[j];
            bool swap = false;
            if (g_app.cat_sort == CSORT_SCORE) {
                int p1 = (g_app.cat_stats[cur].total > 0) ? (g_app.cat_stats[cur].supported * 1000) / g_app.cat_stats[cur].total : 0;
                int p2 = (g_app.cat_stats[key].total > 0) ? (g_app.cat_stats[key].supported * 1000) / g_app.cat_stats[key].total : 0;
                if (p1 < p2) swap = true;
                else if (p1 == p2 && g_app.cat_stats[cur].supported < g_app.cat_stats[key].supported) swap = true;
            } else if (g_app.cat_sort == CSORT_NAME) {
                if (str_icmp_ascii(g_cats[cur].name, g_cats[key].name) > 0) swap = true;
            }
            if (!swap) break;
            g_app.vis_cats[j + 1] = g_app.vis_cats[j];
            j--;
        }
        g_app.vis_cats[j + 1] = key;
    }

    if (g_app.cat_cursor >= g_app.vis_cat_count) g_app.cat_cursor = (g_app.vis_cat_count > 0) ? (g_app.vis_cat_count - 1) : 0;
    if (g_app.cat_scroll > g_app.cat_cursor) g_app.cat_scroll = g_app.cat_cursor;
    if (g_app.cat_scroll < 0) g_app.cat_scroll = 0;
    g_app.sel_char_offset = 0;
}

static void rebuild_visible_apis() {
    g_app.vis_api_count = 0;
    for (int i = 0; i < API_COUNT; i++) {
        if ((int)g_apis[i].cat != g_app.active_cat) continue;
        bool sup = (g_app.api_addrs[i] != 0);
        if (g_app.api_filter == AFILT_SUP && !sup) continue;
        if (g_app.api_filter == AFILT_UNSUP && sup) continue;
        g_app.vis_apis[g_app.vis_api_count++] = i;
    }
    if (g_app.api_cursor >= g_app.vis_api_count) g_app.api_cursor = (g_app.vis_api_count > 0) ? (g_app.vis_api_count - 1) : 0;
    if (g_app.api_scroll > g_app.api_cursor) g_app.api_scroll = g_app.api_cursor;
    if (g_app.api_scroll < 0) g_app.api_scroll = 0;
    g_app.sel_char_offset = 0;
}

static void run_api_scan() {
    memset(g_app.cat_stats, 0, sizeof(g_app.cat_stats));
    g_app.total_supported = 0;
    g_app.cat_ok_cnt = 0;
    g_app.cat_part_cnt = 0;
    g_app.cat_no_cnt = 0;

    for (int i = 0; i < API_COUNT; i++) {
        VMUINT32 addr = (VMUINT32)vm_get_sym_entry((char*)g_apis[i].name);
        g_app.api_addrs[i] = addr;
        int c = (int)g_apis[i].cat;
        g_app.cat_stats[c].total++;
        if (addr != 0) {
            g_app.cat_stats[c].supported++;
            g_app.total_supported++;
        }
    }

    for (int c = 0; c < CAT_COUNT; c++) {
        if (g_app.cat_stats[c].supported == 0) {
            g_app.cat_stats[c].status = ST_UNSUP;
            g_app.cat_no_cnt++;
        } else if (g_app.cat_stats[c].supported == g_app.cat_stats[c].total) {
            g_app.cat_stats[c].status = ST_SUP;
            g_app.cat_ok_cnt++;
        } else {
            g_app.cat_stats[c].status = ST_PARTIAL;
            g_app.cat_part_cnt++;
        }
    }

    rebuild_visible_categories();
}

static void show_notice(const char* title, const char* l1, const char* l2, const char* l3) {
    strncpy(g_app.notice_title, title, sizeof(g_app.notice_title) - 1); g_app.notice_title[sizeof(g_app.notice_title) - 1] = 0;
    strncpy(g_app.notice_line1, l1, sizeof(g_app.notice_line1) - 1); g_app.notice_line1[sizeof(g_app.notice_line1) - 1] = 0;
    strncpy(g_app.notice_line2, l2, sizeof(g_app.notice_line2) - 1); g_app.notice_line2[sizeof(g_app.notice_line2) - 1] = 0;
    strncpy(g_app.notice_line3, l3, sizeof(g_app.notice_line3) - 1); g_app.notice_line3[sizeof(g_app.notice_line3) - 1] = 0;
    set_ui_mode(MODE_POPUP_NOTICE);
}

static void export_report_txt() {
    VMWCHAR path[260], fname[32];
    safe_ascii_to_ucs2(fname, 32, "\\api_report.txt");
    safe_wstrncpy_zero(path, g_app.app_dir, 260);
    safe_wstrncat_zero(path, fname, 260);

    VMFILE f = vm_file_open(path, MODE_CREATE_ALWAYS_WRITE, 1);
    if (f < 0) {
        show_notice("Export Failed", "Cannot create file", "api_report.txt", "Check storage/perms");
        return;
    }

    char line[160];
    VMUINT written = 0;
    int pct = (API_COUNT > 0) ? ((g_app.total_supported * 100) / API_COUNT) : 0;
    sprintf(line, "# MRE API Report: %d / %d (%d%%) | OK:%d Part:%d No:%d\r\n\r\n",
            g_app.total_supported, API_COUNT, pct, g_app.cat_ok_cnt, g_app.cat_part_cnt, g_app.cat_no_cnt);
    vm_file_write(f, line, (VMUINT)strlen(line), &written);

    for (int c = 0; c < CAT_COUNT; c++) {
        const char* st = (g_app.cat_stats[c].status == ST_SUP) ? "Supported"
                       : (g_app.cat_stats[c].status == ST_PARTIAL) ? "Partial" : "Unsupported";
        sprintf(line, "# === %s (%d/%d - %s) ===\r\n",
                g_cats[c].name, g_app.cat_stats[c].supported, g_app.cat_stats[c].total, st);
        vm_file_write(f, line, (VMUINT)strlen(line), &written);

        for (int i = 0; i < API_COUNT; i++) {
            if ((int)g_apis[i].cat != c) continue;
            sprintf(line, "%s->%08X\r\n", g_apis[i].name, (unsigned int)g_app.api_addrs[i]);
            vm_file_write(f, line, (VMUINT)strlen(line), &written);
        }
        vm_file_write(f, (void*)"\r\n", 2, &written);
    }

    vm_file_close(f);
    sprintf(line, "Score: %d/%d (%d%%)", g_app.total_supported, API_COUNT, pct);
    show_notice("Report Exported", "Saved api_report.txt", "in app folder.", line);
}

// ============================================================================
// MODULE 6: On-Demand Rich-Text Reader (Help & API Details)
// ============================================================================
static void reader_unload() {
    if (g_app.reader) { vm_free(g_app.reader); g_app.reader = NULL; }
}

static bool help_load(int topic_idx) {
    reader_unload();
    g_app.reader = (TextReaderState*)vm_calloc((int)sizeof(TextReaderState));
    if (!g_app.reader) return false;
    if (topic_idx < 0 || topic_idx >= HELP_TOPIC_COUNT) topic_idx = 0;
    g_app.reader->topic_idx = topic_idx;

    vm_graphic_set_font(VM_SMALL_FONT);
    int max_w = g_app.screen_w - 18; if (max_w < 60) max_w = 60;
    VMWCHAR wbody[1024];
    utf8_markup_to_ucs2(g_help_articles[topic_idx].body, wbody, 1024, true);
    g_app.reader->total_lines = wrap_rich_text(wbody, max_w, MAX_HELP_LINES, &g_app.reader->lines[0][0], TEXT_LINE_STRIDE);
    return true;
}

static bool api_info_load(int api_idx) {
    reader_unload();
    if (api_idx < 0 || api_idx >= API_COUNT) return false;
    g_app.reader = (TextReaderState*)vm_calloc((int)sizeof(TextReaderState));
    if (!g_app.reader) return false;
    g_app.active_api_idx = api_idx;

    vm_graphic_set_font(VM_SMALL_FONT);
    int max_w = g_app.screen_w - 18; if (max_w < 60) max_w = 60;

    VMUINT32 addr = g_app.api_addrs[api_idx];
    int c = (int)g_apis[api_idx].cat;
    char body[512];
    sprintf(body,
        "{Symbol:}\n%s\n\n"
        "{Status:} %s\n"
        "{Entry Addr:} %08X\n"
        "{Category:} %s (%d/%d)\n"
        "{MRE Docs:} %s\n",
        g_apis[api_idx].name,
        (addr != 0) ? "Supported" : "Unsupported",
        (unsigned int)addr,
        g_cats[c].name, g_app.cat_stats[c].supported, g_app.cat_stats[c].total,
        g_apis[api_idx].in_docs ? "Documented in MRE SDK" : "Extra / Undocumented");

    VMWCHAR wbody[512];
    utf8_markup_to_ucs2(body, wbody, 512, true);
    g_app.reader->total_lines = wrap_rich_text(wbody, max_w, MAX_HELP_LINES, &g_app.reader->lines[0][0], TEXT_LINE_STRIDE);
    return true;
}

// ============================================================================
// MODULE 7: Power, Timers & Drawing Primitives
// ============================================================================
static void apply_power_saving_mode() {
    vm_switch_power_saving_mode(g_app.keep_screen_on ? turn_off_mode : turn_on_mode);
}

static void timer_tick(VMINT tid) {
    bool needs_repaint = false;
    if (g_app.ui_mode == MODE_CATEGORIES || g_app.ui_mode == MODE_CAT_DETAIL) {
        if (++g_app.scroll_tick_counter >= 4) {
            g_app.scroll_tick_counter = 0;
            g_app.sel_char_offset++;
            needs_repaint = true;
        }
    }
    if (g_app.show_clock && ++g_app.clock_tick_counter >= 15) {
        g_app.clock_tick_counter = 0;
        needs_repaint = true;
    }
    if (needs_repaint) trigger_repaint();
}

static void numeric_timeout(VMINT tid) {
    if (g_app.numeric_len > 0) {
        int target = atoi(g_app.numeric_buf);
        int br = g_app.footer_h + (g_app.ui_mode == MODE_CATEGORIES ? g_app.dock_h : 0);
        int ih = g_app.font_h + 4; if (ih <= 0) ih = 18;
        int vis = (g_app.screen_h - g_app.header_h - br) / ih; if (vis < 1) vis = 1;

        if (g_app.ui_mode == MODE_CATEGORIES && target >= 1 && target <= g_app.vis_cat_count) {
            g_app.cat_cursor = target - 1;
            if (g_app.cat_cursor < g_app.cat_scroll) g_app.cat_scroll = g_app.cat_cursor;
            else if (g_app.cat_cursor >= g_app.cat_scroll + vis) g_app.cat_scroll = g_app.cat_cursor - vis + 1;
            if (g_app.cat_scroll < 0) g_app.cat_scroll = 0;
            g_app.sel_char_offset = 0;
        } else if (g_app.ui_mode == MODE_CAT_DETAIL && target >= 1 && target <= g_app.vis_api_count) {
            g_app.api_cursor = target - 1;
            if (g_app.api_cursor < g_app.api_scroll) g_app.api_scroll = g_app.api_cursor;
            else if (g_app.api_cursor >= g_app.api_scroll + vis) g_app.api_scroll = g_app.api_cursor - vis + 1;
            if (g_app.api_scroll < 0) g_app.api_scroll = 0;
            g_app.sel_char_offset = 0;
        }
        g_app.numeric_len = 0; g_app.numeric_buf[0] = 0;
        trigger_repaint();
    }
}

static void draw_text(int x, int y, const VMWCHAR* str, vm_graphic_color col) {
    if (x < 0) x = 0; if (y < 0) y = 0;
    vm_graphic_setcolor(&col);
    vm_graphic_textout_to_layer(g_app.layer_hdl, x, y, (VMWSTR)str, vm_wstrlen((VMWSTR)str));
}

static void draw_ascii(int x, int y, const char* str, vm_graphic_color col) {
    VMWCHAR wstr[128]; safe_ascii_to_ucs2(wstr, 128, str); draw_text(x, y, wstr, col);
}

static void draw_text_truncated(int x, int y, const VMWCHAR* str, int max_w, vm_graphic_color col) {
    if (x < 0) x = 0; if (y < 0) y = 0; if (max_w <= 0 || !str) return;
    int len = vm_wstrlen((VMWSTR)str); if (len <= 0) return;
    VMWCHAR buf[160]; if (len >= 159) len = 158; safe_wstrncpy_zero(buf, str, len + 1);
    int total_w = vm_graphic_get_string_width(buf);
    if (total_w > max_w) {
        int avg = total_w / len; if (avg <= 0) avg = 6;
        int est = max_w / avg; if (est >= len) est = len - 1; if (est < 1) est = 1;
        buf[est] = 0; while (est > 0 && vm_graphic_get_string_width(buf) > max_w) buf[--est] = 0;
        len = est;
    }
    if (len > 0) { vm_graphic_setcolor(&col); vm_graphic_textout_to_layer(g_app.layer_hdl, x, y, buf, len); }
}

static void draw_ascii_truncated(int x, int y, const char* str, int max_w, vm_graphic_color col) {
    VMWCHAR wstr[128]; safe_ascii_to_ucs2(wstr, 128, str); draw_text_truncated(x, y, wstr, max_w, col);
}

struct PopupListGeom { int px, py, pw, ph, title_h, row_h, visible_count, total_count; };

static PopupListGeom calc_popup_list_geom(int total_count, bool has_title) {
    PopupListGeom g;
    int sw = g_app.screen_w, sh = g_app.screen_h, fh = g_app.font_h;
    g.total_count = total_count; g.row_h = fh + 4; if (g.row_h < 14) g.row_h = 14;
    g.title_h = has_title ? (fh + 8) : 0; g.pw = sw - 20; if (g.pw < 80) g.pw = sw; g.px = (sw - g.pw) / 2;
    int max_vis = ((sh - g_app.footer_h - 8) - g.title_h - 12) / g.row_h; if (max_vis < 1) max_vis = 1;
    g.visible_count = (total_count < max_vis) ? total_count : max_vis; if (g.visible_count < 1) g.visible_count = 1;
    g.ph = g.title_h + g.visible_count * g.row_h + 12; g.py = (sh - g_app.footer_h - g.ph) / 2; if (g.py < 4) g.py = 4;
    return g;
}

static void adjust_popup_scroll(int total_count, int visible_count) {
    if (visible_count < 1) visible_count = 1;
    if (total_count <= 0) { g_app.menu_cursor = 0; g_app.menu_scroll = 0; return; }
    if (g_app.menu_cursor < 0) g_app.menu_cursor = 0;
    if (g_app.menu_cursor >= total_count) g_app.menu_cursor = total_count - 1;
    if (g_app.menu_cursor < g_app.menu_scroll) g_app.menu_scroll = g_app.menu_cursor;
    else if (g_app.menu_cursor >= g_app.menu_scroll + visible_count) g_app.menu_scroll = g_app.menu_cursor - visible_count + 1;
    int max_s = total_count - visible_count; if (max_s < 0) max_s = 0;
    if (g_app.menu_scroll > max_s) g_app.menu_scroll = max_s;
    if (g_app.menu_scroll < 0) g_app.menu_scroll = 0;
}

static void draw_popup_list_frame_and_sb(const PopupListGeom* g, const char* title, const Theme* th) {
    vm_graphic_setcolor((vm_graphic_color*)&th->popup_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, g->px, g->py, g->pw, g->ph);
    vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_rect_ex(g_app.layer_hdl, g->px, g->py, g->pw, g->ph);
    if (title && g->title_h > 0) {
        draw_ascii_truncated(g->px + 8, g->py + 5, title, g->pw - 16, th->header_text);
        vm_graphic_setcolor((vm_graphic_color*)&th->popup_border);
        vm_graphic_line_ex(g_app.layer_hdl, g->px + 1, g->py + g->title_h + 1, g->px + g->pw - 2, g->py + g->title_h + 1);
    }
    if (g->total_count > g->visible_count && g->visible_count > 0) {
        int sb_x = g->px + g->pw - 7, sb_y = g->py + g->title_h + 6, sb_h = g->visible_count * g->row_h;
        vm_graphic_color tc = lerp_color(th->popup_bg, th->popup_border, 45);
        vm_graphic_setcolor(&tc); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, sb_y, 4, sb_h);
        int th_h = (g->visible_count * sb_h) / g->total_count; if (th_h < 6) th_h = 6;
        int max_s = g->total_count - g->visible_count;
        int ty = sb_y + (max_s > 0 ? (g_app.menu_scroll * (sb_h - th_h)) / max_s : 0);
        vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, ty, 4, th_h);
    }
}

static int get_active_popup_total_items() {
    switch (g_app.ui_mode) {
        case MODE_MENU:          return MENU_ITEM_COUNT;
        case MODE_SETTINGS_MENU: return SETTINGS_MENU_ITEM_COUNT;
        case MODE_THEME_SELECT:  return THEME_COUNT;
        case MODE_SORT_SELECT:   return CSORT_COUNT;
        case MODE_HELP_INDEX:    return HELP_TOPIC_COUNT;
        default:                 return 0;
    }
}

static bool active_popup_has_title() { return (g_app.ui_mode != MODE_MENU); }

// ============================================================================
// MODULE 8: UI Rendering
// ============================================================================
static void draw_score_dock(const Theme* th) {
    int sw = g_app.screen_w, sh = g_app.screen_h, fh = g_app.font_h;
    int my = sh - g_app.footer_h - g_app.dock_h;
    vm_graphic_setcolor((vm_graphic_color*)&th->marquee_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, 0, my, sw, g_app.dock_h);
    vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_line_ex(g_app.layer_hdl, 0, my, sw - 1, my);

    int pct = (API_COUNT > 0) ? ((g_app.total_supported * 100) / API_COUNT) : 0;
    char l1[48], l1r[32];
    sprintf(l1, "Score: %d/%d (%d%%)", g_app.total_supported, API_COUNT, pct);
    draw_ascii(6, my + 2, l1, th->item_playing);

    sprintf(l1r, "OK:%d ~:%d X:%d", g_app.cat_ok_cnt, g_app.cat_part_cnt, g_app.cat_no_cnt);
    VMWCHAR wr[32]; safe_ascii_to_ucs2(wr, 32, l1r);
    draw_text(sw - vm_graphic_get_string_width(wr) - 6, my + 2, wr, th->marquee_text);

    int l2y = my + fh + 3;
    if (g_app.vis_cat_count > 0 && g_app.cat_cursor < g_app.vis_cat_count) {
        int cid = g_app.vis_cats[g_app.cat_cursor];
        const CategoryStat* cs = &g_app.cat_stats[cid];
        const char* st = (cs->status == ST_SUP) ? "Supported"
                       : (cs->status == ST_PARTIAL) ? "Partial Support" : "Unsupported";
        char l2[96];
        sprintf(l2, "%s: %s (%d/%d)", g_cats[cid].name, st, cs->supported, cs->total);
        vm_graphic_color c2 = (cs->status == ST_SUP) ? th->item_playing
                            : (cs->status == ST_PARTIAL) ? th->marquee_text
                            : lerp_color(th->item_text, th->bg, 25);
        draw_ascii_truncated(6, l2y, l2, sw - 12, c2);
    } else {
        draw_ascii_truncated(6, l2y, "No categories match filter", sw - 12, th->item_text);
    }
}

static void render_screen() {
    vm_graphic_active_layer(g_app.layer_hdl);
    vm_graphic_set_font(VM_SMALL_FONT);

    const Theme* th = &g_themes[g_app.cur_theme];
    int sw = g_app.screen_w, sh = g_app.screen_h, fh = g_app.font_h;

    vm_graphic_setcolor((vm_graphic_color*)&th->bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, 0, 0, sw, sh);
    vm_graphic_setcolor((vm_graphic_color*)&th->header_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, 0, 0, sw, g_app.header_h);
    vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_line_ex(g_app.layer_hdl, 0, g_app.header_h - 1, sw - 1, g_app.header_h - 1);

    char title_buf[64];
    const char* header_title = "MRE API Check";
    switch (g_app.ui_mode) {
        case MODE_CATEGORIES:
            sprintf(title_buf, "API Groups (%d/%d)",
                    g_app.vis_cat_count > 0 ? g_app.cat_cursor + 1 : 0, g_app.vis_cat_count);
            header_title = title_buf; break;
        case MODE_CAT_DETAIL:
            sprintf(title_buf, "%s (%d/%d)",
                    g_cats[g_app.active_cat].name,
                    g_app.cat_stats[g_app.active_cat].supported,
                    g_app.cat_stats[g_app.active_cat].total);
            header_title = title_buf; break;
        case MODE_API_INFO:           header_title = "API Details"; break;
        case MODE_MENU:               header_title = "MRE API Check"; break;
        case MODE_SETTINGS_MENU:      header_title = "Settings"; break;
        case MODE_THEME_SELECT:       header_title = "Select Theme"; break;
        case MODE_SORT_SELECT:        header_title = "Sort Categories"; break;
        case MODE_HELP_INDEX:         header_title = "Help Topics"; break;
        case MODE_HELP_READER:        header_title = g_app.reader ? g_help_articles[g_app.reader->topic_idx].title : "Help"; break;
        case MODE_POPUP_CONFIRM_EXIT: header_title = "Exit"; break;
        case MODE_POPUP_ABOUT:        header_title = "About"; break;
        case MODE_POPUP_NOTICE:       header_title = "Notice"; break;
    }

    int header_text_y = (g_app.header_h - fh) / 2, right_used_w = 6;
    if (g_app.numeric_len > 0) {
        char jb[32]; sprintf(jb, "#%s_", g_app.numeric_buf);
        VMWCHAR wj[32]; safe_ascii_to_ucs2(wj, 32, jb);
        int jw = vm_graphic_get_string_width(wj);
        vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, sw - jw - 10, 2, jw + 6, g_app.header_h - 4);
        draw_text(sw - jw - 7, header_text_y, wj, th->item_selected_text);
        right_used_w = jw + 14;
    } else {
        if (g_app.show_clock) {
            vm_time_t sys_t;
            if (vm_get_time(&sys_t) == 0) {
                char cb[16]; sprintf(cb, "%02d:%02d", sys_t.hour, sys_t.min);
                VMWCHAR wc[16]; safe_ascii_to_ucs2(wc, 16, cb);
                int cw = vm_graphic_get_string_width(wc);
                draw_text(sw - cw - 6, header_text_y, wc, th->header_text);
                right_used_w += cw + 6;
            }
        }
        if ((g_app.ui_mode == MODE_CATEGORIES || g_app.ui_mode == MODE_CAT_DETAIL) && sw >= 128) {
            const char* fstr = (g_app.ui_mode == MODE_CATEGORIES)
                ? CAT_FILTER_NAMES[g_app.cat_filter]
                : (g_app.api_filter == AFILT_ALL ? "All" : (g_app.api_filter == AFILT_SUP ? "Sup" : "No"));
            VMWCHAR wi[16]; safe_ascii_to_ucs2(wi, 16, fstr);
            int iw = vm_graphic_get_string_width(wi), bx = sw - right_used_w - iw - 8;
            bool active_f = (g_app.ui_mode == MODE_CATEGORIES) ? (g_app.cat_filter != CFILT_ALL) : (g_app.api_filter != AFILT_ALL);
            if (active_f) {
                vm_graphic_color bbg = th->item_playing, bfg = (color_luma(bbg) > 135) ? make_color(10, 10, 10) : make_color(255, 255, 255);
                vm_graphic_setcolor(&bbg); vm_graphic_fill_rect_ex(g_app.layer_hdl, bx, 2, iw + 6, g_app.header_h - 4);
                vm_graphic_setcolor(&bfg); vm_graphic_rect_ex(g_app.layer_hdl, bx, 2, iw + 6, g_app.header_h - 4);
                draw_text(bx + 3, header_text_y, wi, bfg);
            } else {
                vm_graphic_color bbg = th->header_bg, bfg = lerp_color(th->header_bg, th->header_text, 65);
                vm_graphic_setcolor(&bbg); vm_graphic_fill_rect_ex(g_app.layer_hdl, bx, 2, iw + 6, g_app.header_h - 4);
                vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_rect_ex(g_app.layer_hdl, bx, 2, iw + 6, g_app.header_h - 4);
                draw_text(bx + 3, header_text_y, wi, bfg);
            }
            right_used_w += iw + 12;
        }
    }
    draw_ascii_truncated(6, header_text_y, header_title, sw - right_used_w - 8, th->header_text);

    if ((g_app.ui_mode == MODE_HELP_READER || g_app.ui_mode == MODE_API_INFO) && g_app.reader) {
        int body_top = g_app.header_h + 4, body_bot = sh - g_app.footer_h - 4;
        int line_h = fh + 3; if (line_h < 14) line_h = 14;
        int vis = (body_bot - body_top > 0) ? ((body_bot - body_top) / line_h) : 1; if (vis < 1) vis = 1;
        int max_s = g_app.reader->total_lines - vis; if (max_s < 0) max_s = 0;
        if (g_app.reader->scroll_line > max_s) g_app.reader->scroll_line = max_s;
        if (g_app.reader->scroll_line < 0) g_app.reader->scroll_line = 0;

        for (int i = 0; i < vis; i++) {
            int idx = g_app.reader->scroll_line + i; if (idx >= g_app.reader->total_lines) break;
            if (g_app.reader->lines[idx][0]) draw_styled_ucs2_line(6, body_top + i * line_h, g_app.reader->lines[idx], th->item_text, th->item_playing);
        }
        if (g_app.reader->total_lines > vis) {
            int sb_x = sw - 6, sb_y = body_top, sb_h = body_bot - body_top;
            vm_graphic_color tc = lerp_color(th->bg, th->popup_border, 45);
            vm_graphic_setcolor(&tc); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, sb_y, 4, sb_h);
            int th_h = (vis * sb_h) / g_app.reader->total_lines; if (th_h < 8) th_h = 8;
            int ty = sb_y + (max_s > 0 ? (g_app.reader->scroll_line * (sb_h - th_h)) / max_s : 0);
            vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, ty, 4, th_h);
        }
    } else if (g_app.ui_mode == MODE_CAT_DETAIL) {
        int bottom_reserved = g_app.footer_h;
        int body_h = sh - g_app.header_h - bottom_reserved;
        if (body_h > 0) {
            int item_h = fh + 4; if (item_h <= 0) item_h = 18;
            int vis = body_h / item_h; if (vis < 1) vis = 1;
            int max_s = g_app.vis_api_count - vis; if (max_s < 0) max_s = 0;
            if (g_app.api_scroll > max_s) g_app.api_scroll = max_s;
            if (g_app.api_scroll < 0) g_app.api_scroll = 0;

            for (int i = 0; i < vis; i++) {
                int idx = g_app.api_scroll + i; if (idx >= g_app.vis_api_count) break;
                int aidx = g_app.vis_apis[idx];
                int iy = g_app.header_h + i * item_h; if (iy + item_h > g_app.header_h + body_h) break;
                bool is_sel = (idx == g_app.api_cursor);
                bool sup = (g_app.api_addrs[aidx] != 0);
                if (is_sel) {
                    vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg);
                    vm_graphic_fill_rect_ex(g_app.layer_hdl, 2, iy, sw - 10, item_h);
                }

                vm_graphic_color rc = is_sel ? (sup ? th->item_playing_selected : th->item_selected_text)
                                             : (sup ? th->item_playing : lerp_color(th->item_text, th->bg, 35));

                const char* pfx = sup ? "[+] " : "[-] ";
                VMWCHAR wpfx[12]; safe_ascii_to_ucs2(wpfx, 12, pfx);
                int pfx_w = vm_graphic_get_string_width(wpfx);
                draw_text(5, iy + 2, wpfx, rc);

                char addr_s[16];
                if (sup) sprintf(addr_s, "%08X", (unsigned int)g_app.api_addrs[aidx]);
                else strcpy(addr_s, "00000000");
                VMWCHAR waddr[16]; safe_ascii_to_ucs2(waddr, 16, addr_s);
                int addr_w = vm_graphic_get_string_width(waddr);
                draw_text(sw - 10 - addr_w, iy + 2, waddr, rc);

                int nx = 5 + pfx_w, nw = (sw - 14 - addr_w) - nx;
                if (nw > 8) {
                    VMWCHAR wn[128]; safe_ascii_to_ucs2(wn, 128, g_apis[aidx].name);
                    int fl = vm_wstrlen(wn), fw = vm_graphic_get_string_width(wn);
                    if (is_sel && fw > nw) {
                        int off = g_app.sel_char_offset % (fl + 5);
                        draw_text_truncated(nx, iy + 2, (off < fl) ? (wn + off) : wn, nw, rc);
                    } else draw_text_truncated(nx, iy + 2, wn, nw, rc);
                }
            }
            if (g_app.vis_api_count > vis && vis > 0) {
                int sb_x = sw - 6, sb_y = g_app.header_h + 2, sb_h = body_h - 4;
                vm_graphic_color tc = lerp_color(th->bg, th->popup_border, 45);
                vm_graphic_setcolor(&tc); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, sb_y, 4, sb_h);
                int th_h = (vis * sb_h) / g_app.vis_api_count; if (th_h < 8) th_h = 8;
                int ty = sb_y + (max_s > 0 ? (g_app.api_scroll * (sb_h - th_h)) / max_s : 0);
                vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, ty, 4, th_h);
            }
        }
    } else {
        int bottom_reserved = g_app.footer_h + g_app.dock_h;
        int body_h = sh - g_app.header_h - bottom_reserved;
        if (body_h > 0) {
            int item_h = fh + 4; if (item_h <= 0) item_h = 18;
            int vis = body_h / item_h; if (vis < 1) vis = 1;
            int max_s = g_app.vis_cat_count - vis; if (max_s < 0) max_s = 0;
            if (g_app.cat_scroll > max_s) g_app.cat_scroll = max_s;
            if (g_app.cat_scroll < 0) g_app.cat_scroll = 0;

            for (int i = 0; i < vis; i++) {
                int idx = g_app.cat_scroll + i; if (idx >= g_app.vis_cat_count) break;
                int cid = g_app.vis_cats[idx];
                const CategoryStat* cs = &g_app.cat_stats[cid];
                int iy = g_app.header_h + i * item_h; if (iy + item_h > g_app.header_h + body_h) break;
                bool is_sel = (idx == g_app.cat_cursor);
                if (is_sel) {
                    vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg);
                    vm_graphic_fill_rect_ex(g_app.layer_hdl, 2, iy, sw - 10, item_h);
                }

                vm_graphic_color rc;
                const char* badge;
                if (cs->status == ST_SUP) {
                    badge = "[OK] ";
                    rc = is_sel ? th->item_playing_selected : th->item_playing;
                } else if (cs->status == ST_PARTIAL) {
                    badge = "[~]  ";
                    rc = is_sel ? th->item_selected_text : th->marquee_text;
                } else {
                    badge = "[NO] ";
                    rc = is_sel ? th->item_selected_text : lerp_color(th->item_text, th->bg, 35);
                }

                VMWCHAR wbadge[12]; safe_ascii_to_ucs2(wbadge, 12, badge);
                int bw = vm_graphic_get_string_width(wbadge);
                draw_text(5, iy + 2, wbadge, rc);

                char cnt_s[16]; sprintf(cnt_s, "%d/%d", cs->supported, cs->total);
                VMWCHAR wcnt[16]; safe_ascii_to_ucs2(wcnt, 16, cnt_s);
                int cw = vm_graphic_get_string_width(wcnt);
                draw_text(sw - 10 - cw, iy + 2, wcnt, rc);

                int nx = 5 + bw, nw = (sw - 14 - cw) - nx;
                if (nw > 8) {
                    VMWCHAR wn[64]; safe_ascii_to_ucs2(wn, 64, g_cats[cid].name);
                    int fl = vm_wstrlen(wn), fw = vm_graphic_get_string_width(wn);
                    if (is_sel && fw > nw) {
                        int off = g_app.sel_char_offset % (fl + 5);
                        draw_text_truncated(nx, iy + 2, (off < fl) ? (wn + off) : wn, nw, rc);
                    } else draw_text_truncated(nx, iy + 2, wn, nw, rc);
                }
            }
            if (g_app.vis_cat_count > vis && vis > 0) {
                int sb_x = sw - 6, sb_y = g_app.header_h + 2, sb_h = body_h - 4;
                vm_graphic_color tc = lerp_color(th->bg, th->popup_border, 45);
                vm_graphic_setcolor(&tc); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, sb_y, 4, sb_h);
                int th_h = (vis * sb_h) / g_app.vis_cat_count; if (th_h < 8) th_h = 8;
                int ty = sb_y + (max_s > 0 ? (g_app.cat_scroll * (sb_h - th_h)) / max_s : 0);
                vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, sb_x, ty, 4, th_h);
            }
        }
        draw_score_dock(th);
    }

    if (g_app.ui_mode == MODE_MENU) {
        PopupListGeom g = calc_popup_list_geom(MENU_ITEM_COUNT, false);
        adjust_popup_scroll(MENU_ITEM_COUNT, g.visible_count);
        draw_popup_list_frame_and_sb(&g, NULL, th);
        const char* items[MENU_ITEM_COUNT] = {
            "View Category",
            "Export TXT Report",
            "Rescan APIs",
            "Settings >",
            "Help",
            "About"
        };
        for (int i = 0; i < g.visible_count; i++) {
            int idx = g_app.menu_scroll + i; if (idx >= MENU_ITEM_COUNT) break;
            int iy = g.py + 6 + i * g.row_h;
            if (idx == g_app.menu_cursor) {
                vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, g.px + 3, iy - 1, g.pw - 12, g.row_h);
                draw_ascii_truncated(g.px + 8, iy + 1, items[idx], g.pw - 18, th->item_selected_text);
            } else draw_ascii_truncated(g.px + 8, iy + 1, items[idx], g.pw - 18, th->item_text);
        }
    } else if (g_app.ui_mode == MODE_SETTINGS_MENU) {
        PopupListGeom g = calc_popup_list_geom(SETTINGS_MENU_ITEM_COUNT, true);
        adjust_popup_scroll(SETTINGS_MENU_ITEM_COUNT, g.visible_count);
        draw_popup_list_frame_and_sb(&g, "Settings:", th);
        char ci[32], ki[32];
        sprintf(ci, "Show Clock: %s", g_app.show_clock ? "On" : "Off");
        sprintf(ki, "Keep Screen On: %s", g_app.keep_screen_on ? "On" : "Off");
        const char* items[SETTINGS_MENU_ITEM_COUNT] = { "Themes", ci, ki };
        for (int i = 0; i < g.visible_count; i++) {
            int idx = g_app.menu_scroll + i; if (idx >= SETTINGS_MENU_ITEM_COUNT) break;
            int iy = g.py + g.title_h + 6 + i * g.row_h;
            if (idx == g_app.menu_cursor) {
                vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, g.px + 4, iy - 1, g.pw - 12, g.row_h);
                draw_ascii_truncated(g.px + 8, iy + 1, items[idx], g.pw - 18, th->item_selected_text);
            } else draw_ascii_truncated(g.px + 8, iy + 1, items[idx], g.pw - 18, th->item_text);
        }
    } else if (g_app.ui_mode == MODE_THEME_SELECT || g_app.ui_mode == MODE_SORT_SELECT || g_app.ui_mode == MODE_HELP_INDEX) {
        int total = get_active_popup_total_items();
        PopupListGeom g = calc_popup_list_geom(total, true);
        adjust_popup_scroll(total, g.visible_count);
        const char* pt = (g_app.ui_mode == MODE_THEME_SELECT) ? "Select Color Theme:"
                       : (g_app.ui_mode == MODE_SORT_SELECT) ? "Sort Categories By:" : "Help Topics:";
        draw_popup_list_frame_and_sb(&g, pt, th);
        for (int i = 0; i < g.visible_count; i++) {
            int idx = g_app.menu_scroll + i; if (idx >= total) break;
            int iy = g.py + g.title_h + 6 + i * g.row_h;
            vm_graphic_color col = (idx == g_app.menu_cursor) ? th->item_selected_text : th->item_text;
            if (idx == g_app.menu_cursor) { vm_graphic_setcolor((vm_graphic_color*)&th->item_selected_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, g.px + 4, iy - 1, g.pw - 12, g.row_h); }
            char ln[64];
            if (g_app.ui_mode == MODE_THEME_SELECT) { sprintf(ln, "%s %s", (idx == g_app.cur_theme ? "*" : " "), g_themes[idx].name); draw_ascii_truncated(g.px + 8, iy + 1, ln, g.pw - 18, col); }
            else if (g_app.ui_mode == MODE_SORT_SELECT) { sprintf(ln, "%s %s", (idx == (int)g_app.cat_sort ? "*" : " "), CAT_SORT_NAMES[idx]); draw_ascii_truncated(g.px + 8, iy + 1, ln, g.pw - 18, col); }
            else draw_ascii_truncated(g.px + 8, iy + 1, g_help_articles[idx].title, g.pw - 18, col);
        }
    } else if (g_app.ui_mode == MODE_POPUP_CONFIRM_EXIT) {
        int pw = sw - 40, ph = fh * 2 + 20, px = (sw - pw) / 2, py = (sh - ph) / 2;
        vm_graphic_setcolor((vm_graphic_color*)&th->popup_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, px, py, pw, ph);
        vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_rect_ex(g_app.layer_hdl, px, py, pw, ph);
        draw_ascii_truncated(px + 14, py + (ph - fh) / 2, "Exit API Checker?", pw - 28, th->item_text);
    } else if (g_app.ui_mode == MODE_POPUP_ABOUT) {
        const char* av = "Made with Gemini 4 Hydrogen. Ver. 1.2";
        VMWCHAR wa[64]; safe_ascii_to_ucs2(wa, 64, av);
        int pw = sw - 20; bool one = (vm_graphic_get_string_width(wa) <= pw - 24);
        int ph = fh * (one ? 3 : 4) + 26, px = 10, py = (sh - ph) / 2;
        vm_graphic_setcolor((vm_graphic_color*)&th->popup_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, px, py, pw, ph);
        vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_rect_ex(g_app.layer_hdl, px, py, pw, ph);
        draw_ascii_truncated(px + 12, py + 10, "http://stacorp.mw.lt", pw - 24, th->item_playing);
        if (one) draw_ascii(px + 12, py + 14 + fh, av, th->item_text);
        else { draw_ascii_truncated(px + 12, py + 14 + fh, "Made with Gemini 4 Hydrogen.", pw - 24, th->item_text); draw_ascii_truncated(px + 12, py + 16 + fh * 2, "Ver. 1.2", pw - 24, th->item_text); }
    } else if (g_app.ui_mode == MODE_POPUP_NOTICE) {
        int pw = sw - 20, ph = fh * 5 + 32, px = 10, py = (sh - ph) / 2;
        vm_graphic_setcolor((vm_graphic_color*)&th->popup_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, px, py, pw, ph);
        vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_rect_ex(g_app.layer_hdl, px, py, pw, ph);
        draw_ascii_truncated(px + 10, py + 6, g_app.notice_title, pw - 20, th->item_playing);
        draw_ascii_truncated(px + 10, py + 8 + fh, g_app.notice_line1, pw - 20, th->item_text);
        draw_ascii_truncated(px + 10, py + 10 + fh * 2, g_app.notice_line2, pw - 20, th->item_text);
        draw_ascii_truncated(px + 10, py + 12 + fh * 3, g_app.notice_line3, pw - 20, th->item_text);
        draw_ascii_truncated(px + 10, py + 16 + fh * 4, "[Press OK/RSK or Tap]", pw - 20, th->header_text);
    }

    int fy = sh - g_app.footer_h;
    vm_graphic_setcolor((vm_graphic_color*)&th->softkey_bg); vm_graphic_fill_rect_ex(g_app.layer_hdl, 0, fy, sw, g_app.footer_h);
    vm_graphic_setcolor((vm_graphic_color*)&th->popup_border); vm_graphic_line_ex(g_app.layer_hdl, 0, fy, sw - 1, fy);

    const char *lsk = "Options", *rsk = "Exit";
    if (g_app.ui_mode == MODE_CAT_DETAIL) { lsk = "Filter"; rsk = "Back"; }
    else if (g_app.ui_mode == MODE_API_INFO) { lsk = ""; rsk = "Close"; }
    else if (g_app.ui_mode == MODE_MENU || g_app.ui_mode == MODE_SETTINGS_MENU ||
             g_app.ui_mode == MODE_SORT_SELECT || g_app.ui_mode == MODE_HELP_INDEX) { lsk = "Select"; rsk = "Back"; }
    else if (g_app.ui_mode == MODE_THEME_SELECT) { lsk = "Toggle"; rsk = "Done"; }
    else if (g_app.ui_mode == MODE_HELP_READER) { lsk = "Topics"; rsk = "Back"; }
    else if (g_app.ui_mode == MODE_POPUP_CONFIRM_EXIT) { lsk = "Yes"; rsk = "No"; }
    else if (g_app.ui_mode == MODE_POPUP_ABOUT) { lsk = ""; rsk = "Close"; }
    else if (g_app.ui_mode == MODE_POPUP_NOTICE) { lsk = ""; rsk = "OK"; }

    int sy = fy + (g_app.footer_h - fh) / 2;
    if (lsk[0]) draw_ascii(10, sy, lsk, th->softkey_text);
    if (rsk[0]) { VMWCHAR wr[32]; safe_ascii_to_ucs2(wr, 32, rsk); draw_text(sw - vm_graphic_get_string_width(wr) - 10, sy, wr, th->softkey_text); }

    VMINT h = g_app.layer_hdl;
    vm_graphic_flush_layer(&h, 1);
}

static void trigger_repaint() { render_screen(); }

static void set_ui_mode_with_cursor(AppUIMode mode, int cursor) {
    if ((g_app.ui_mode == MODE_HELP_READER || g_app.ui_mode == MODE_API_INFO) &&
        mode != MODE_HELP_READER && mode != MODE_API_INFO) {
        reader_unload();
    }
    g_app.ui_mode = mode;
    g_app.menu_cursor = cursor;
    g_app.menu_scroll = 0;
    g_app.sel_char_offset = 0;
    trigger_repaint();
}

static void set_ui_mode(AppUIMode mode) { set_ui_mode_with_cursor(mode, 0); }

// ============================================================================
// MODULE 9: Input Handlers & Lifecycle
// ============================================================================
static void handle_key_event(VMINT event, VMINT keycode) {
    if (event != VM_KEY_EVENT_DOWN && event != VM_KEY_EVENT_REPEAT) return;

    if (g_app.ui_mode == MODE_POPUP_CONFIRM_EXIT) {
if (keycode == VM_KEY_LEFT_SOFTKEY || keycode == VM_KEY_OK) {
            vm_switch_power_saving_mode(turn_on_mode);
            vm_exit_app();
        }
        else if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_CLEAR || keycode == VM_KEY_BACK) {
            set_ui_mode(MODE_CATEGORIES);
        }
        return;
    }

    if (g_app.ui_mode == MODE_POPUP_ABOUT || g_app.ui_mode == MODE_POPUP_NOTICE) {
        if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_OK || keycode == VM_KEY_CLEAR ||
            keycode == VM_KEY_LEFT_SOFTKEY || keycode == VM_KEY_BACK) {
            set_ui_mode(MODE_CATEGORIES);
        }
        return;
    }

    if (g_app.ui_mode == MODE_HELP_INDEX) {
        if (keycode == VM_KEY_UP) g_app.menu_cursor = (g_app.menu_cursor + HELP_TOPIC_COUNT - 1) % HELP_TOPIC_COUNT;
        else if (keycode == VM_KEY_DOWN) g_app.menu_cursor = (g_app.menu_cursor + 1) % HELP_TOPIC_COUNT;
        else if (keycode == VM_KEY_OK || keycode == VM_KEY_LEFT_SOFTKEY) {
            if (help_load(g_app.menu_cursor)) set_ui_mode(MODE_HELP_READER);
            else show_notice("Memory Error", "Failed to load help", "", "");
            return;
        } else if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_BACK || keycode == VM_KEY_CLEAR) {
            set_ui_mode_with_cursor(MODE_MENU, 4);
            return;
        }
        trigger_repaint(); return;
    }

    if ((g_app.ui_mode == MODE_HELP_READER || g_app.ui_mode == MODE_API_INFO) && g_app.reader) {
        int lh = g_app.font_h + 3; if (lh < 14) lh = 14;
        int vis = (g_app.screen_h - g_app.header_h - g_app.footer_h - 8) / lh; if (vis < 1) vis = 1;
        int max_s = g_app.reader->total_lines - vis; if (max_s < 0) max_s = 0;

        if (keycode == VM_KEY_UP && g_app.reader->scroll_line > 0) g_app.reader->scroll_line--;
        else if (keycode == VM_KEY_DOWN && g_app.reader->scroll_line < max_s) g_app.reader->scroll_line++;
        else if (keycode == VM_KEY_LEFT || keycode == VM_KEY_STAR) {
            g_app.reader->scroll_line -= vis;
            if (g_app.reader->scroll_line < 0) g_app.reader->scroll_line = 0;
        } else if (keycode == VM_KEY_RIGHT || keycode == VM_KEY_POUND) {
            g_app.reader->scroll_line += vis;
            if (g_app.reader->scroll_line > max_s) g_app.reader->scroll_line = max_s;
        } else if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_LEFT_SOFTKEY ||
                   keycode == VM_KEY_OK || keycode == VM_KEY_BACK || keycode == VM_KEY_CLEAR) {
            if (g_app.ui_mode == MODE_HELP_READER) set_ui_mode_with_cursor(MODE_HELP_INDEX, g_app.reader->topic_idx);
            else set_ui_mode(MODE_CAT_DETAIL);
            return;
        }
        trigger_repaint(); return;
    }

    if (g_app.ui_mode == MODE_THEME_SELECT) {
        if (keycode == VM_KEY_UP) g_app.menu_cursor = (g_app.menu_cursor + THEME_COUNT - 1) % THEME_COUNT;
        else if (keycode == VM_KEY_DOWN) g_app.menu_cursor = (g_app.menu_cursor + 1) % THEME_COUNT;
        else if (keycode == VM_KEY_OK || keycode == VM_KEY_LEFT_SOFTKEY) g_app.cur_theme = g_app.menu_cursor;
        else if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_BACK || keycode == VM_KEY_CLEAR) {
            set_ui_mode_with_cursor(g_app.return_mode, g_app.return_cursor);
            return;
        }
        trigger_repaint(); return;
    }

    if (g_app.ui_mode == MODE_SORT_SELECT) {
        if (keycode == VM_KEY_UP) g_app.menu_cursor = (g_app.menu_cursor + CSORT_COUNT - 1) % CSORT_COUNT;
        else if (keycode == VM_KEY_DOWN) g_app.menu_cursor = (g_app.menu_cursor + 1) % CSORT_COUNT;
        else if (keycode == VM_KEY_OK || keycode == VM_KEY_LEFT_SOFTKEY) {
            g_app.cat_sort = (CatSort)g_app.menu_cursor;
            rebuild_visible_categories();
            set_ui_mode_with_cursor(g_app.return_mode, g_app.return_cursor);
            return;
        } else if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_BACK || keycode == VM_KEY_CLEAR) {
            set_ui_mode_with_cursor(g_app.return_mode, g_app.return_cursor);
            return;
        }
        trigger_repaint(); return;
    }

    if (g_app.ui_mode == MODE_SETTINGS_MENU) {
        if (keycode == VM_KEY_UP) g_app.menu_cursor = (g_app.menu_cursor + SETTINGS_MENU_ITEM_COUNT - 1) % SETTINGS_MENU_ITEM_COUNT;
        else if (keycode == VM_KEY_DOWN) g_app.menu_cursor = (g_app.menu_cursor + 1) % SETTINGS_MENU_ITEM_COUNT;
        else if (keycode == VM_KEY_LEFT || keycode == VM_KEY_RIGHT) {
            if (g_app.menu_cursor == 1) g_app.show_clock = !g_app.show_clock;
            else if (g_app.menu_cursor == 2) { g_app.keep_screen_on = !g_app.keep_screen_on; apply_power_saving_mode(); }
        } else if (keycode == VM_KEY_OK || keycode == VM_KEY_LEFT_SOFTKEY) {
            switch (g_app.menu_cursor) {
                case 0:
                    g_app.return_mode = MODE_SETTINGS_MENU; g_app.return_cursor = 0;
                    set_ui_mode_with_cursor(MODE_THEME_SELECT, g_app.cur_theme);
                    return;
                case 1: g_app.show_clock = !g_app.show_clock; break;
                case 2: g_app.keep_screen_on = !g_app.keep_screen_on; apply_power_saving_mode(); break;
            }
        } else if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_BACK || keycode == VM_KEY_CLEAR) {
            set_ui_mode_with_cursor(MODE_MENU, 3);
            return;
        }
        trigger_repaint(); return;
    }

    if (g_app.ui_mode == MODE_MENU) {
        if (keycode == VM_KEY_UP) g_app.menu_cursor = (g_app.menu_cursor + MENU_ITEM_COUNT - 1) % MENU_ITEM_COUNT;
        else if (keycode == VM_KEY_DOWN) g_app.menu_cursor = (g_app.menu_cursor + 1) % MENU_ITEM_COUNT;
        else if (keycode == VM_KEY_OK || keycode == VM_KEY_LEFT_SOFTKEY) {
            switch (g_app.menu_cursor) {
                case 0:
                    if (g_app.vis_cat_count > 0) {
                        g_app.active_cat = g_app.vis_cats[g_app.cat_cursor];
                        g_app.api_filter = AFILT_ALL;
                        g_app.api_cursor = 0; g_app.api_scroll = 0;
                        rebuild_visible_apis();
                        set_ui_mode(MODE_CAT_DETAIL);
                    } else {
                        set_ui_mode(MODE_CATEGORIES);
                    }
                    return;
                case 1: export_report_txt(); return;
                case 2:
                    run_api_scan();
                    show_notice("Rescan Complete", "All MRE symbols", "re-checked via", "vm_get_sym_entry()");
                    return;
                case 3: set_ui_mode(MODE_SETTINGS_MENU); return;
                case 4: set_ui_mode(MODE_HELP_INDEX); return;
                case 5: set_ui_mode(MODE_POPUP_ABOUT); return;
            }
        } else if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_BACK || keycode == VM_KEY_CLEAR) {
            set_ui_mode(MODE_CATEGORIES);
            return;
        }
        trigger_repaint(); return;
    }

    if (g_app.ui_mode == MODE_CAT_DETAIL) {
        if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_BACK || keycode == VM_KEY_CLEAR || keycode == VM_KEY_LEFT) {
            g_app.numeric_len = 0; g_app.numeric_buf[0] = 0;
            set_ui_mode(MODE_CATEGORIES);
            return;
        }
        if (keycode == VM_KEY_LEFT_SOFTKEY || keycode == VM_KEY_RIGHT) {
            g_app.api_filter = (ApiFilter)((g_app.api_filter + 1) % AFILT_COUNT);
            rebuild_visible_apis();
            trigger_repaint();
            return;
        }
        if (keycode == VM_KEY_OK) {
            if (g_app.vis_api_count > 0 && g_app.api_cursor >= 0 && g_app.api_cursor < g_app.vis_api_count) {
                if (api_info_load(g_app.vis_apis[g_app.api_cursor])) set_ui_mode(MODE_API_INFO);
                else show_notice("Memory Error", "Failed to load info", "", "");
            }
            return;
        }
        if (keycode >= VM_KEY_NUM0 && keycode <= VM_KEY_NUM9) {
            if (g_app.numeric_len < 4) {
                g_app.numeric_buf[g_app.numeric_len++] = '0' + (keycode - VM_KEY_NUM0);
                g_app.numeric_buf[g_app.numeric_len] = 0;
                if (g_app.numeric_timer != 0) vm_delete_timer_ex(g_app.numeric_timer);
                g_app.numeric_timer = vm_create_timer_ex(NUMERIC_INPUT_TIMEOUT_MS, numeric_timeout);
                trigger_repaint();
            }
            return;
        }

        int prev = g_app.api_cursor;
        if (keycode == VM_KEY_STAR) { g_app.api_cursor -= 10; if (g_app.api_cursor < 0) g_app.api_cursor = 0; }
        else if (keycode == VM_KEY_POUND) { g_app.api_cursor += 10; if (g_app.api_cursor >= g_app.vis_api_count) g_app.api_cursor = g_app.vis_api_count - 1; }
        else if (keycode == VM_KEY_UP && g_app.api_cursor > 0) g_app.api_cursor--;
        else if (keycode == VM_KEY_DOWN && g_app.api_cursor < g_app.vis_api_count - 1) g_app.api_cursor++;
        if (g_app.api_cursor < 0) g_app.api_cursor = 0;
        if (g_app.api_cursor != prev) g_app.sel_char_offset = 0;

        int ih = g_app.font_h + 4; if (ih <= 0) ih = 18;
        int vis = (g_app.screen_h - g_app.header_h - g_app.footer_h) / ih; if (vis < 1) vis = 1;
        if (g_app.api_cursor < g_app.api_scroll) g_app.api_scroll = g_app.api_cursor;
        else if (g_app.api_cursor >= g_app.api_scroll + vis) g_app.api_scroll = g_app.api_cursor - vis + 1;
        if (g_app.api_scroll < 0) g_app.api_scroll = 0;
        trigger_repaint();
        return;
    }

    // --- MODE_CATEGORIES (Main Results Screen) ---
    if (keycode == VM_KEY_RIGHT_SOFTKEY || keycode == VM_KEY_CLEAR || keycode == VM_KEY_BACK) {
        set_ui_mode(MODE_POPUP_CONFIRM_EXIT);
        return;
    }
    if (keycode == VM_KEY_LEFT_SOFTKEY) { set_ui_mode(MODE_MENU); return; }
    if (keycode == VM_KEY_LEFT) {
        g_app.return_mode = MODE_CATEGORIES; g_app.return_cursor = 0;
        set_ui_mode_with_cursor(MODE_SORT_SELECT, (int)g_app.cat_sort);
        return;
    }
    if (keycode == VM_KEY_RIGHT) {
        g_app.cat_filter = (CatFilter)((g_app.cat_filter + 1) % CFILT_COUNT);
        rebuild_visible_categories();
        trigger_repaint();
        return;
    }
    if (keycode == VM_KEY_OK) {
        if (g_app.vis_cat_count > 0 && g_app.cat_cursor >= 0 && g_app.cat_cursor < g_app.vis_cat_count) {
            g_app.active_cat = g_app.vis_cats[g_app.cat_cursor];
            g_app.api_filter = AFILT_ALL;
            g_app.api_cursor = 0; g_app.api_scroll = 0;
            rebuild_visible_apis();
            set_ui_mode(MODE_CAT_DETAIL);
        }
        return;
    }
    if (keycode >= VM_KEY_NUM0 && keycode <= VM_KEY_NUM9) {
        if (g_app.numeric_len < 4) {
            g_app.numeric_buf[g_app.numeric_len++] = '0' + (keycode - VM_KEY_NUM0);
            g_app.numeric_buf[g_app.numeric_len] = 0;
            if (g_app.numeric_timer != 0) vm_delete_timer_ex(g_app.numeric_timer);
            g_app.numeric_timer = vm_create_timer_ex(NUMERIC_INPUT_TIMEOUT_MS, numeric_timeout);
            trigger_repaint();
        }
        return;
    }

    int prev_sel = g_app.cat_cursor;
    if (keycode == VM_KEY_STAR) { g_app.cat_cursor -= 10; if (g_app.cat_cursor < 0) g_app.cat_cursor = 0; }
    else if (keycode == VM_KEY_POUND) { g_app.cat_cursor += 10; if (g_app.cat_cursor >= g_app.vis_cat_count) g_app.cat_cursor = g_app.vis_cat_count - 1; }
    else if (keycode == VM_KEY_UP && g_app.cat_cursor > 0) g_app.cat_cursor--;
    else if (keycode == VM_KEY_DOWN && g_app.cat_cursor < g_app.vis_cat_count - 1) g_app.cat_cursor++;
    if (g_app.cat_cursor < 0) g_app.cat_cursor = 0;
    if (g_app.cat_cursor != prev_sel) g_app.sel_char_offset = 0;

    int br = g_app.footer_h + g_app.dock_h;
    int item_h = g_app.font_h + 4; if (item_h <= 0) item_h = 18;
    int vis = (g_app.screen_h - g_app.header_h - br) / item_h; if (vis < 1) vis = 1;
    if (g_app.cat_cursor < g_app.cat_scroll) g_app.cat_scroll = g_app.cat_cursor;
    else if (g_app.cat_cursor >= g_app.cat_scroll + vis) g_app.cat_scroll = g_app.cat_cursor - vis + 1;
    if (g_app.cat_scroll < 0) g_app.cat_scroll = 0;
    trigger_repaint();
}

static void handle_pen_tap_released(VMINT x, VMINT y) {
    int sw = g_app.screen_w, sh = g_app.screen_h;
    if (y >= sh - g_app.footer_h) {
        handle_key_event(VM_KEY_EVENT_DOWN, (x < sw / 2) ? VM_KEY_LEFT_SOFTKEY : VM_KEY_RIGHT_SOFTKEY);
        return;
    }
    if (g_app.ui_mode == MODE_POPUP_ABOUT || g_app.ui_mode == MODE_POPUP_NOTICE) {
        set_ui_mode(MODE_CATEGORIES);
        return;
    }
    if (g_app.ui_mode == MODE_POPUP_CONFIRM_EXIT) return;

    int total = get_active_popup_total_items();
    if (total > 0) {
        PopupListGeom g = calc_popup_list_geom(total, active_popup_has_title());
        if (x < g.px || x >= g.px + g.pw || y < g.py || y >= g.py + g.ph) {
            handle_key_event(VM_KEY_EVENT_DOWN, VM_KEY_RIGHT_SOFTKEY);
            return;
        }
        int rt = g.py + g.title_h + 6, rb = rt + g.visible_count * g.row_h;
        if (y >= rt && y < rb) {
            if (total > g.visible_count && x >= g.px + g.pw - 14) {
                if (y < (rt + rb) / 2) { g_app.menu_scroll -= g.visible_count; if (g_app.menu_scroll < 0) g_app.menu_scroll = 0; }
                else { g_app.menu_scroll += g.visible_count; if (g_app.menu_scroll > total - g.visible_count) g_app.menu_scroll = total - g.visible_count; }
                g_app.menu_cursor = g_app.menu_scroll;
                trigger_repaint();
                return;
            }
            int tapped = g_app.menu_scroll + (y - rt) / g.row_h;
            if (tapped >= 0 && tapped < total) {
                if (g_app.menu_cursor == tapped) handle_key_event(VM_KEY_EVENT_DOWN, VM_KEY_OK);
                else { g_app.menu_cursor = tapped; trigger_repaint(); }
            }
        }
        return;
    }

    if (g_app.ui_mode == MODE_HELP_READER || g_app.ui_mode == MODE_API_INFO) {
        int top = g_app.header_h + 4, bot = sh - g_app.footer_h - 4;
        if (y >= top && y < bot) handle_key_event(VM_KEY_EVENT_DOWN, (y < (top + bot) / 2) ? VM_KEY_STAR : VM_KEY_POUND);
        return;
    }

    if (g_app.ui_mode == MODE_CAT_DETAIL) {
        if (y < g_app.header_h) {
            handle_key_event(VM_KEY_EVENT_DOWN, (x >= sw / 2) ? VM_KEY_LEFT_SOFTKEY : VM_KEY_RIGHT_SOFTKEY);
            return;
        }
        int body_h = sh - g_app.header_h - g_app.footer_h;
        int item_h = g_app.font_h + 4; if (item_h <= 0) item_h = 18;
        int vis = (body_h > 0) ? (body_h / item_h) : 1;
        if (y >= g_app.header_h && y < sh - g_app.footer_h) {
            if (g_app.vis_api_count > vis && x >= sw - 12) {
                if (y < g_app.header_h + body_h / 2) g_app.api_scroll -= vis; else g_app.api_scroll += vis;
                int max_s = g_app.vis_api_count - vis; if (max_s < 0) max_s = 0;
                if (g_app.api_scroll < 0) g_app.api_scroll = 0; if (g_app.api_scroll > max_s) g_app.api_scroll = max_s;
                trigger_repaint();
                return;
            }
            int tapped = g_app.api_scroll + ((y - g_app.header_h) / item_h);
            if (tapped >= 0 && tapped < g_app.vis_api_count) {
                if (g_app.api_cursor == tapped) handle_key_event(VM_KEY_EVENT_DOWN, VM_KEY_OK);
                else { g_app.api_cursor = tapped; g_app.sel_char_offset = 0; trigger_repaint(); }
            }
        }
        return;
    }

    if (g_app.ui_mode == MODE_CATEGORIES) {
        if (y < g_app.header_h) {
            handle_key_event(VM_KEY_EVENT_DOWN, (x >= sw / 2) ? VM_KEY_RIGHT : VM_KEY_LEFT);
            return;
        }
        int bottom_reserved = g_app.footer_h + g_app.dock_h;
        if (y >= sh - bottom_reserved && y < sh - g_app.footer_h) {
            run_api_scan();
            show_notice("Rescan Complete", "All MRE symbols", "re-checked via", "vm_get_sym_entry()");
            return;
        }
        int body_h = sh - g_app.header_h - bottom_reserved;
        int item_h = g_app.font_h + 4; if (item_h <= 0) item_h = 18;
        int vis = (body_h > 0) ? (body_h / item_h) : 1;
        if (y >= g_app.header_h && y < sh - bottom_reserved) {
            if (g_app.vis_cat_count > vis && x >= sw - 12) {
                if (y < g_app.header_h + body_h / 2) g_app.cat_scroll -= vis; else g_app.cat_scroll += vis;
                int max_s = g_app.vis_cat_count - vis; if (max_s < 0) max_s = 0;
                if (g_app.cat_scroll < 0) g_app.cat_scroll = 0; if (g_app.cat_scroll > max_s) g_app.cat_scroll = max_s;
                trigger_repaint();
                return;
            }
            int tapped = g_app.cat_scroll + ((y - g_app.header_h) / item_h);
            if (tapped >= 0 && tapped < g_app.vis_cat_count) {
                if (g_app.cat_cursor == tapped) handle_key_event(VM_KEY_EVENT_DOWN, VM_KEY_OK);
                else { g_app.cat_cursor = tapped; g_app.sel_char_offset = 0; trigger_repaint(); }
            }
        }
    }
}

static void handle_pen_event(VMINT event, VMINT x, VMINT y) {
    if (event == VM_PEN_EVENT_TAP) {
        g_app.pen_down_x = x; g_app.pen_down_y = y; g_app.pen_last_y = y; g_app.pen_moved = false;
        return;
    }
    if (event == VM_PEN_EVENT_MOVE) {
        int dy_t = y - g_app.pen_down_y, dx_t = x - g_app.pen_down_x;
        if (dy_t < 0) dy_t = -dy_t; if (dx_t < 0) dx_t = -dx_t;
        if (!g_app.pen_moved && (dy_t > 8 || dx_t > 8)) g_app.pen_moved = true;
        if (g_app.pen_moved) {
            int step = g_app.font_h + 4; if (step < 14) step = 14;
            int rows = (g_app.pen_last_y - y) / step;
            if (rows != 0) {
                g_app.pen_last_y -= rows * step;
                if (g_app.ui_mode == MODE_CATEGORIES) {
                    int br = g_app.footer_h + g_app.dock_h;
                    int vis = (g_app.screen_h - g_app.header_h - br) / step; if (vis < 1) vis = 1;
                    int max_s = g_app.vis_cat_count - vis; if (max_s < 0) max_s = 0;
                    g_app.cat_scroll += rows; if (g_app.cat_scroll < 0) g_app.cat_scroll = 0; if (g_app.cat_scroll > max_s) g_app.cat_scroll = max_s;
                    trigger_repaint();
                } else if (g_app.ui_mode == MODE_CAT_DETAIL) {
                    int vis = (g_app.screen_h - g_app.header_h - g_app.footer_h) / step; if (vis < 1) vis = 1;
                    int max_s = g_app.vis_api_count - vis; if (max_s < 0) max_s = 0;
                    g_app.api_scroll += rows; if (g_app.api_scroll < 0) g_app.api_scroll = 0; if (g_app.api_scroll > max_s) g_app.api_scroll = max_s;
                    trigger_repaint();
                } else if ((g_app.ui_mode == MODE_HELP_READER || g_app.ui_mode == MODE_API_INFO) && g_app.reader) {
                    int lh = g_app.font_h + 3; if (lh < 14) lh = 14;
                    int vis = (g_app.screen_h - g_app.header_h - g_app.footer_h - 8) / lh; if (vis < 1) vis = 1;
                    int max_s = g_app.reader->total_lines - vis; if (max_s < 0) max_s = 0;
                    g_app.reader->scroll_line += rows; if (g_app.reader->scroll_line < 0) g_app.reader->scroll_line = 0; if (g_app.reader->scroll_line > max_s) g_app.reader->scroll_line = max_s;
                    trigger_repaint();
                } else {
                    int total = get_active_popup_total_items();
                    if (total > 0) {
                        PopupListGeom g = calc_popup_list_geom(total, active_popup_has_title());
                        int max_s = total - g.visible_count; if (max_s < 0) max_s = 0;
                        g_app.menu_scroll += rows; if (g_app.menu_scroll < 0) g_app.menu_scroll = 0; if (g_app.menu_scroll > max_s) g_app.menu_scroll = max_s;
                        if (g_app.menu_cursor < g_app.menu_scroll) g_app.menu_cursor = g_app.menu_scroll;
                        if (g_app.menu_cursor >= g_app.menu_scroll + g.visible_count) g_app.menu_cursor = g_app.menu_scroll + g.visible_count - 1;
                        trigger_repaint();
                    }
                }
            }
        }
        return;
    }
    if (event == VM_PEN_EVENT_RELEASE) {
        if (!g_app.pen_moved) handle_pen_tap_released(x, y);
        g_app.pen_moved = false;
    }
}

static void handle_sysevt(VMINT message, VMINT param) {
    switch (message) {
        case VM_MSG_CREATE: {
            memset(&g_app, 0, sizeof(AppContext));
            g_app.screen_w = vm_graphic_get_screen_width();
            g_app.screen_h = vm_graphic_get_screen_height();
            vm_graphic_set_font(VM_SMALL_FONT);
            int fh = vm_graphic_get_character_height();
            g_app.font_h = (fh > 0) ? fh : 14;

            g_app.header_h = g_app.font_h + 6;
            g_app.footer_h = g_app.font_h + 6;
            g_app.dock_h   = (g_app.font_h + 2) * 2 + 4;

            g_app.cur_theme = THEME_BASIC_DARK;
            g_app.show_clock = true;
            g_app.keep_screen_on = false;
            g_app.ui_mode = MODE_CATEGORIES;
            g_app.return_mode = MODE_CATEGORIES;

            VMWCHAR exec_path[260];
            if (vm_get_exec_filename(exec_path) == 0) {
                extract_dir_from_path(exec_path, g_app.app_dir, 260);
            }

            g_app.layer_hdl = vm_graphic_create_layer(0, 0, g_app.screen_w, g_app.screen_h, VM_NO_TRANS_COLOR);
            vm_graphic_active_layer(g_app.layer_hdl);

            apply_power_saving_mode();
            run_api_scan();
            g_app.engine_timer = vm_create_timer(ENGINE_TIMER_MS, timer_tick);
            trigger_repaint();
            break;
        }
        case VM_MSG_ACTIVE:
            vm_graphic_active_layer(g_app.layer_hdl);
            apply_power_saving_mode();
            trigger_repaint();
            break;
        case VM_MSG_INACTIVE:
        case VM_MSG_HIDE:
            vm_switch_power_saving_mode(turn_on_mode);
            break;
        case VM_MSG_PAINT:
            trigger_repaint();
            break;
        case VM_MSG_QUIT:
            vm_switch_power_saving_mode(turn_on_mode);
            reader_unload();
            if (g_app.engine_timer != 0) vm_delete_timer(g_app.engine_timer);
            if (g_app.numeric_timer != 0) vm_delete_timer_ex(g_app.numeric_timer);
            if (g_app.layer_hdl >= 0) vm_graphic_delete_layer(g_app.layer_hdl);
            break;
    }
}

void vm_main(void) {
    vm_reg_sysevt_callback(handle_sysevt);
    vm_reg_keyboard_callback(handle_key_event);
    vm_reg_pen_callback(handle_pen_event);
}
