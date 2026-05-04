/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2002-2025  The Bochs Project
//
//  This library is free software; you can redistribute it and/or
//  modify it under the terms of the GNU Lesser General Public
//  License as published by the Free Software Foundation; either
//  version 2 of the License, or (at your option) any later version.
//
//  This library is distributed in the hope that it will be useful,
//  but WITHOUT ANY WARRANTY; without even the implied warranty of
//  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
//  Lesser General Public License for more details.
//
//  You should have received a copy of the GNU Lesser General Public
//  License along with this library; if not, write to the Free Software
//  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA
//
/////////////////////////////////////////////////////////////////////////

// See siminterface.h for description of the siminterface concept.
// Basically, the siminterface is visible from both the simulator and
// the configuration user interface, and allows them to talk to each other.

#include "param_names.h"
#include "iodev.h"
//注释，没有这个文件#include "bx_debug/debug.h"
//注释，没有这个文件#include "virt_timer.h"
#if BX_USB_DEBUGGER
#include "gui/usb_debug.h"
#endif

bx_simulator_interface_c* SIM = NULL;
//注释，暂时不用logfunctions* siminterface_log = NULL;
bx_list_c* root_param = NULL;
#define LOG_THIS siminterface_log->

// bx_simulator_interface just defines the interface that the Bochs simulator
// and the gui will use to talk to each other.  None of the methods of
// bx_simulator_interface are implemented; they are all virtual.  The
// bx_real_sim_c class is a child of bx_simulator_interface_c, and it
// implements all the methods.  The idea is that a gui needs to know only
// definition of bx_simulator_interface to talk to Bochs.  The gui should
// not need to include bochs.h.
//
// I made this separation to ensure that all guis use the siminterface to do
// access bochs internals, instead of accessing things like
// bx_keyboard.s.internal_buffer[4] (or whatever) directly. -Bryce
//

static int rt_conf_id = 0;

typedef struct _rt_conf_entry_t {
    int id;
    void* device;
    rt_conf_handler_t handler;
    struct _rt_conf_entry_t* next;
} rt_conf_entry_t;

typedef struct _addon_option_t {
    const char* name;
    addon_option_parser_t parser;
    addon_option_save_t savefn;
    struct _addon_option_t* next;
} addon_option_t;

class bx_real_sim_c : public bx_simulator_interface_c {
    bxevent_handler bxevent_callback;
    void* bxevent_callback_data;
    const char* registered_ci_name;
    config_interface_callback_t ci_callback;
    void* ci_callback_data;
    rt_conf_entry_t* rt_conf_entries;
    addon_option_t* addon_options;
    bool init_done;
    bool ci_started;
    bool enabled;
    // save context to jump to if we must quit unexpectedly
    jmp_buf* quit_context;
    int exit_code;
    unsigned param_id;
    bool bx_debug_gui;
    bool bx_log_viewer;
    bool wxsel;
public:
    bx_real_sim_c();
    virtual ~bx_real_sim_c() {}
    virtual void set_quit_context(jmp_buf* context) { quit_context = context; }
    virtual bool get_init_done() { return init_done; }
    virtual int set_init_done(bool n);
    virtual bool get_ci_started() { return ci_started; }
    virtual void reset_all_param();
    // new param methods
    virtual bx_param_c* get_param(const char* pname, bx_param_c* base = NULL);
    virtual bx_param_num_c* get_param_num(const char* pname, bx_param_c* base = NULL);
    virtual bx_param_string_c* get_param_string(const char* pname, bx_param_c* base = NULL);
    virtual bx_param_bool_c* get_param_bool(const char* pname, bx_param_c* base = NULL);
    virtual bx_param_enum_c* get_param_enum(const char* pname, bx_param_c* base = NULL);
    virtual Bit32u gen_param_id() { return param_id++; }
    virtual int get_n_log_modules();
    virtual const char* get_logfn_name(int mod);
    virtual int get_logfn_id(const char* name);
    virtual const char* get_prefix(int mod);
    virtual int get_log_action(int mod, int level);
    virtual void set_log_action(int mod, int level, int action);
    virtual const char* get_action_name(int action);
    virtual int is_action_name(const char* val);
#if 0 //注释：其中的logfunctions在logio.h中暂时不需要
    virtual int get_default_log_action(int level) {
        return logfunctions::get_default_action(level);
    }
    virtual void set_default_log_action(int level, int action) {
        logfunctions::set_default_action(level, action);
    }
#endif
    virtual const char* get_log_level_name(int level);
//注释：其中的N_LOGLEV在logio.h中暂时不需要    virtual int get_max_log_level() { return N_LOGLEV; }
    virtual void quit_sim(int code);
    virtual int get_exit_code() { return exit_code; }
    virtual int get_default_rc(char* path, int len);
    virtual int read_rc(const char* path);
    virtual int write_rc(const char* path, int overwrite);
    virtual int get_log_file(char* path, int len);
    virtual int set_log_file(const char* path);
    virtual int get_log_prefix(char* prefix, int len);
    virtual int set_log_prefix(const char* prefix);
    virtual int get_debugger_log_file(char* path, int len);
    virtual int set_debugger_log_file(const char* path);
    virtual void set_notify_callback(bxevent_handler func, void* arg);
    virtual void get_notify_callback(bxevent_handler* func, void** arg);
    virtual BxEvent* sim_to_ci_event(BxEvent* event);
    virtual int log_dlg(const char* prefix, int level, const char* msg, int mode);
    virtual void log_msg(const char* prefix, int level, const char* msg);
    virtual void set_log_viewer(bool val) { bx_log_viewer = val; }
    virtual bool has_log_viewer() const { return bx_log_viewer; }
    virtual int ask_param(bx_param_c* param);
    virtual int ask_param(const char* pname);
    // ask the user for a pathname
    virtual int ask_filename(const char* filename, int maxlen, const char* prompt, const char* the_default, int flags);
    // yes/no dialog
    virtual int ask_yes_no(const char* title, const char* prompt, bool the_default);
    // simple message box
    virtual void message_box(const char* title, const char* message);
    // simple modeless message box
    virtual void* ml_message_box(const char* title, const char* message);
    // kill modeless message box
    virtual void ml_message_box_kill(void* ptr);
    // called at a regular interval, currently by the keyboard handler.
    virtual void periodic();
    virtual int create_disk_image(const char* filename, int sectors, bool overwrite);
    virtual void refresh_ci();
    virtual void refresh_vga() {
        if (init_done) {
//注释没有plugin.h            DEV_vga_refresh(0);
        }
    }
    virtual void handle_events() {
        // maybe need to check if something has been initialized yet?
//gui        bx_gui->handle_events();
    }
    // find first hard drive or cdrom
    bx_param_c* get_first_atadevice(Bit32u search_type);
    bx_param_c* get_first_cdrom() {
        return get_first_atadevice(BX_ATA_DEVICE_CDROM);
    }
    bx_param_c* get_first_hd() {
        return get_first_atadevice(BX_ATA_DEVICE_DISK);
    }
    virtual bool is_pci_device(const char* name);
    virtual bool is_agp_device(const char* name);
#if BX_DEBUGGER
    virtual bool debugger_active() { return bx_dbg.debugger_active; }
    virtual void debug_break();
    virtual void debug_interpret_cmd(char* cmd);
    virtual char* debug_get_next_command();
    virtual void debug_puts(const char* cmd);
#endif
    virtual void register_configuration_interface(
        const char* name,
        config_interface_callback_t callback,
        void* userdata);
    virtual int configuration_interface(const char* name, ci_command_t command);
#if BX_USB_DEBUGGER
    virtual void register_usb_debug_type(int type);
    virtual void usb_debug_trigger(int type, int trigger, Bit64u param0, int param1, int param2);
    virtual int usb_debug_interface(int type, Bit64u param0, int param1, int param2);
#endif
    virtual int begin_simulation(int argc, char* argv[]);
    virtual int register_runtime_config_handler(void* dev, rt_conf_handler_t handler);
    virtual void unregister_runtime_config_handler(int id);
    virtual void update_runtime_options();
    virtual void set_sim_thread_func(is_sim_thread_func_t func) {}
    virtual bool is_sim_thread();
    virtual void set_debug_gui(bool val) { bx_debug_gui = val; }
    virtual bool has_debug_gui() const { return bx_debug_gui; }
    virtual bool is_wx_selected() const { return wxsel; }
    // provide interface to bx_gui->set_display_mode() method for config
    // interfaces to use.
    virtual void set_display_mode(disp_mode_t newmode) {
//gui        if (bx_gui != NULL)
//gui            bx_gui->set_display_mode(newmode);
    }
    virtual bool test_for_text_console();
    // add-on config option support
    virtual bool register_addon_option(const char* keyword, addon_option_parser_t parser, addon_option_save_t save_func);
    virtual bool unregister_addon_option(const char* keyword);
    virtual bool is_addon_option(const char* keyword);
    virtual Bit32s  parse_addon_option(const char* context, int num_params, char* params[]);
    virtual Bit32s  save_addon_options(FILE* fp);

    // statistics
    virtual void init_statistics();
    virtual void cleanup_statistics();
    virtual bx_list_c* get_statistics_root() {
        return (bx_list_c*)get_param("statistics", NULL);
    }

    // save/restore support
    virtual void init_save_restore();
    virtual void cleanup_save_restore();
    virtual bool save_state(const char* checkpoint_path);
    virtual bool restore_config();
    virtual bool restore_logopts();
    virtual bool restore_hardware();
    virtual bx_list_c* get_bochs_root() {
        return (bx_list_c*)get_param("bochs", NULL);
    }
    virtual bool restore_bochs_param(bx_list_c* root, const char* sr_path, const char* restore_name);
    // special config parameter and options functions for plugins
    virtual bool opt_plugin_ctrl(const char* plugname, bool load);
#if BX_NETWORKING
    virtual void init_std_nic_options(const char* name, bx_list_c* menu);
#endif
#if BX_SUPPORT_PCIUSB
    virtual void init_usb_options(const char* usb_name, const char* pname, int maxports, int param0);
#endif
    virtual int  parse_param_from_list(const char* context, const char* param, bx_list_c* base);
    virtual int  parse_nic_params(const char* context, const char* param, bx_list_c* base);
    virtual int  parse_usb_port_params(const char* context, const char* param,
        int maxports, bx_list_c* base);
    virtual int  split_option_list(const char* msg, const char* rawopt, char** argv, int max_argv);
    virtual int  write_param_list(FILE* fp, bx_list_c* base, const char* optname, bool multiline);
#if BX_SUPPORT_PCIUSB
    virtual int  write_usb_options(FILE* fp, int maxports, bx_list_c* base);
#endif
#if BX_USE_GUI_CONSOLE
    virtual int  bx_printf(const char* fmt, ...);
    virtual char* bx_gets(char* s, int size, FILE* stream);
#endif

private:
    bool save_sr_param(FILE* fp, bx_param_c* node, const char* sr_path, int level);
};

// recursive function to find parameters from the path
static bx_param_c* find_param(const char* full_pname, const char* rest_of_pname, bx_param_c* base)
{
    const char* from = rest_of_pname;
    char component[BX_PATHNAME_LEN];
    char* to = component;
    // copy the first piece of pname into component, stopping at first separator
    // or at the end of the string
    while (*from != 0 && *from != '.') {
        *to = *from;
        to++;
        from++;
    }
    *to = 0;
    if (!component[0]) {
//panic        BX_PANIC(("find_param: found empty component in parameter name '%s'", full_pname));
        // or does that mean that we're done?
    }
    if (base->get_type() != BXT_LIST) {
//panic        BX_PANIC(("find_param: base was not a list!"));
    }
//debug    BX_DEBUG(("searching for component '%s' in list '%s'", component, base->get_name()));

    // find the component in the list.
    bx_list_c* list = (bx_list_c*)base;
    bx_param_c* child = list->get_by_name(component);
    // if child not found, there is nothing else that can be done. return NULL.
    if (child == NULL) return NULL;
    if (from[0] == 0) {
        // that was the end of the path, we're done
        return child;
    }
    // continue parsing the path
//assert    BX_ASSERT(from[0] == '.');
    from++;  // skip over the separator
    return find_param(full_pname, from, child);
}

bx_param_c* bx_real_sim_c::get_param(const char* pname, bx_param_c* base)
{
    if (base == NULL)
        base = root_param;
    // to access top level object, look for parameter "."
    if (pname[0] == '.' && pname[1] == 0)
        return base;
    return find_param(pname, pname, base);
}

bx_param_num_c* bx_real_sim_c::get_param_num(const char* pname, bx_param_c* base)
{
    bx_param_c* gen = get_param(pname, base);
    if (gen == NULL) {
//error        BX_ERROR(("get_param_num(%s) could not find a parameter", pname));
        return NULL;
    }
    int type = gen->get_type();
    if (type == BXT_PARAM_NUM || type == BXT_PARAM_BOOL || type == BXT_PARAM_ENUM)
        return (bx_param_num_c*)gen;
//error    BX_ERROR(("get_param_num(%s) could not find a number parameter with that name", pname));
    return NULL;
}

bx_param_string_c* bx_real_sim_c::get_param_string(const char* pname, bx_param_c* base)
{
    bx_param_c* gen = get_param(pname, base);
    if (gen == NULL) {
//error        BX_ERROR(("get_param_string(%s) could not find a parameter", pname));
        return NULL;
    }
    if (gen->get_type() == BXT_PARAM_STRING || gen->get_type() == BXT_PARAM_BYTESTRING)
        return (bx_param_string_c*)gen;
//error    BX_ERROR(("get_param_string(%s) could not find a string parameter with that name", pname));
    return NULL;
}

bx_param_enum_c* bx_real_sim_c::get_param_enum(const char* pname, bx_param_c* base)
{
    bx_param_c* gen = get_param(pname, base);
    if (gen == NULL) {
//error        BX_ERROR(("get_param_enum(%s) could not find a parameter", pname));
        return NULL;
    }
    if (gen->get_type() == BXT_PARAM_ENUM)
        return (bx_param_enum_c*)gen;
//error    BX_ERROR(("get_param_enum(%s) could not find a enum parameter with that name", pname));
    return NULL;
}

bx_param_bool_c* bx_real_sim_c::get_param_bool(const char* pname, bx_param_c* base)
{
    bx_param_c* gen = get_param(pname, base);
    if (gen == NULL) {
//error        BX_ERROR(("get_param_bool(%s) could not find a parameter", pname));
        return NULL;
    }
    if (gen->get_type() == BXT_PARAM_BOOL)
        return (bx_param_bool_c*)gen;
//error    BX_ERROR(("get_param_bool(%s) could not find a bool parameter with that name", pname));
    return NULL;
}
