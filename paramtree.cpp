/////////////////////////////////////////////////////////////////////////
// $Id$
/////////////////////////////////////////////////////////////////////////
//
//  Copyright (C) 2010-2024  The Bochs Project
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

#include "bochs.h"
#include "siminterface.h"
#include "paramtree.h"

/////////////////////////////////////////////////////////////////////////
// define methods of bx_param_* and family
/////////////////////////////////////////////////////////////////////////

extern bx_simulator_interface_c* SIM;
//注释，在logio.h  extern logfunctions* siminterface_log;
extern bx_list_c* root_param;
#define LOG_THIS siminterface_log->

const char* bx_param_c::default_text_format = NULL;

Bit32u bx_param_num_c::default_base = BASE_DEC;

bx_param_c::bx_param_c(Bit32u id, const char* param_name, const char* param_desc)
    : bx_object_c(id),
    parent(NULL),
    description(NULL),
    label(NULL),
    text_format(NULL),
    long_text_format(NULL),
    ask_format(NULL),
    group_name(NULL)
{
    set_type(BXT_PARAM);
    this->name = new char[strlen(param_name) + 1];
    strcpy(this->name, param_name);
    set_description(param_desc);
    set_format(default_text_format);
    set_long_format(default_text_format);
    this->runtime_param = 0;
    this->enabled = 1;
    this->options = 0;
    // dependent_list must be initialized before the set(),
    // because set calls update_dependents().
    dependent_list = NULL;
}

void bx_param_num_c::set_sr_handlers(void* devptr, param_save_handler save, param_restore_handler restore)
{
    sr_devptr = devptr;
    save_handler = save;
    restore_handler = restore;
}

// Save handler: called before file save, Restore handler: called after file restore
void bx_shadow_filedata_c::set_sr_handlers(void* devptr, filedata_save_handler save, filedata_restore_handler restore)
{
    this->sr_devptr = devptr;
    this->save_handler = save;
    this->restore_handler = restore;
}

bx_param_c::bx_param_c(Bit32u id, const char* param_name, const char* param_label, const char* param_desc)
    : bx_object_c(id),
    parent(NULL),
    description(NULL),
    label(NULL),
    text_format(NULL),
    long_text_format(NULL),
    ask_format(NULL),
    group_name(NULL)
{
    set_type(BXT_PARAM);
    this->name = new char[strlen(param_name) + 1];
    strcpy(this->name, param_name);
    set_description(param_desc);
    set_label(param_label);
    set_format(default_text_format);
    set_long_format(default_text_format);
    this->runtime_param = 0;
    this->enabled = 1;
    this->options = 0;
    // dependent_list must be initialized before the set(),
    // because set calls update_dependents().
    dependent_list = NULL;
}

bx_param_c::~bx_param_c()
{
    delete[] name;
    delete[] label;
    delete[] description;
    delete[] text_format;
    delete[] long_text_format;
    delete[] ask_format;
    delete[] group_name;
    delete dependent_list;
}

void bx_param_c::set_description(const char* text)
{
    delete[] this->description;
    if (text) {
        this->description = new char[strlen(text) + 1];
        strcpy(this->description, text);
    }
    else {
        this->description = NULL;
    }
}

void bx_param_c::set_label(const char* text)
{
    delete[] label;
    if (text) {
        label = new char[strlen(text) + 1];
        strcpy(label, text);
    }
    else {
        label = NULL;
    }
}

void bx_param_c::set_format(const char* format)
{
    delete[] text_format;
    if (format) {
        text_format = new char[strlen(format) + 1];
        strcpy(text_format, format);
    }
    else {
        text_format = NULL;
    }
}

void bx_param_c::set_long_format(const char* format)
{
    delete[] long_text_format;
    if (format) {
        long_text_format = new char[strlen(format) + 1];
        strcpy(long_text_format, format);
    }
    else {
        long_text_format = NULL;
    }
}



Bit64s bx_param_num_c::get64()
{
    if (save_handler) {
        return (*save_handler)(sr_devptr, this);
    }
    if (handler) {
        // the handler can decide what value to return and/or do some side effect
        return (*handler)(this, 0, val.number);
    }
    else {
        // just return the value
        return val.number;
    }
}

bx_param_num_c::bx_param_num_c(bx_param_c* parent,
    const char* name,
    const char* label,
    const char* description,
    Bit64s min, Bit64s max, Bit64s initial_val,
    bool is_shadow)
    : bx_param_c(SIM->gen_param_id(), name, label, description)
{
    set_type(BXT_PARAM_NUM);
    this->min = min;
    this->max = max;
    this->initial_val = initial_val;
    this->val.number = initial_val;
    this->handler = NULL;
    this->save_handler = NULL;
    this->restore_handler = NULL;
    this->enable_handler = NULL;
    this->base = default_base;
    this->is_shadow = is_shadow;
    if (!is_shadow) {
        set(initial_val);
    }
    if (parent) {
//assert        BX_ASSERT(parent->get_type() == BXT_LIST);
        this->parent = (bx_list_c*)parent;
        this->parent->add(this);
    }
}

void bx_list_c::add(bx_param_c* param)
{
    if ((get_by_name(param->get_name()) != NULL) && (param->get_parent() == this)) {
//panic        BX_PANIC(("parameter '%s' already exists in list '%s'", param->get_name(), this->get_name()));
        return;
    }
    bx_listitem_t* item = new bx_listitem_t;
    item->param = param;
    item->next = NULL;
    if (list == NULL) {
        list = item;
    }
    else {
        bx_listitem_t* temp = list;
        while (temp->next)
            temp = temp->next;
        temp->next = item;
    }
    if (runtime_param) {
        param->set_runtime_param(1);
    }
    size++;
}

bx_param_c* bx_list_c::get_by_name(const char* name)
{
    bx_listitem_t* temp = list;
    while (temp != NULL) {
        bx_param_c* p = temp->param;
        if (!stricmp(name, p->get_name())) {
            return p;
        }
        temp = temp->next;
    }
    return NULL;
}

bx_list_c::bx_list_c(bx_param_c* parent, const char* name)
    : bx_param_c(SIM->gen_param_id(), name, "")
{
    set_type(BXT_LIST);
    this->size = 0;
    this->list = NULL;
    this->parent = NULL;
    if (parent) {
//assert        BX_ASSERT(parent->get_type() == BXT_LIST);
        this->parent = (bx_list_c*)parent;
        this->parent->add(this);
    }
    this->restore_handler = NULL;
    init("");
}

bx_list_c::bx_list_c(bx_param_c* parent, const char* name, const char* title)
    : bx_param_c(SIM->gen_param_id(), name, "")
{
    set_type(BXT_LIST);
    this->size = 0;
    this->list = NULL;
    this->parent = NULL;
    if (parent) {
//assert        BX_ASSERT(parent->get_type() == BXT_LIST);
        this->parent = (bx_list_c*)parent;
        this->parent->add(this);
    }
    this->restore_handler = NULL;
    init(title);
}

bx_list_c::bx_list_c(bx_param_c* parent, const char* name, const char* title, bx_param_c** init_list)
    : bx_param_c(SIM->gen_param_id(), name, "")
{
    set_type(BXT_LIST);
    this->size = 0;
    this->list = NULL;
    while (init_list[this->size] != NULL)
        add(init_list[this->size]);
    this->parent = NULL;
    if (parent) {
//assert        BX_ASSERT(parent->get_type() == BXT_LIST);
        this->parent = (bx_list_c*)parent;
        this->parent->add(this);
    }
    this->restore_handler = NULL;
    init(title);
}

bx_list_c::~bx_list_c()
{
    if (list != NULL) {
        clear();
    }
    delete[] title;
}


void bx_list_c::init(const char* list_title)
{
    if (list_title) {
        this->title = new char[strlen(list_title) + 1];
        strcpy(this->title, list_title);
    }
    else {
        this->title = new char[1];
        this->title[0] = 0;
    }
    this->options = 0;
    this->choice = 1;
}

bx_param_bool_c::bx_param_bool_c(bx_param_c* parent,
    const char* name,
    const char* label,
    const char* description,
    Bit64s initial_val,
    bool is_shadow)
    : bx_param_num_c(parent, name, label, description, 0, 1, initial_val, is_shadow)
{
    set_type(BXT_PARAM_BOOL);
}

bx_shadow_bool_c::bx_shadow_bool_c(bx_param_c* parent,
    const char* name,
    bool* ptr_to_real_val)
    : bx_param_bool_c(parent, name, NULL, NULL, (Bit64s)*ptr_to_real_val, 1)
{
    val.pbool = ptr_to_real_val;
}

// Signed 64 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit64s* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT64S, BX_MAX_BIT64S, *ptr_to_real_val, 1)
{
    this->varsize = 64;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT64S >> (63 - (highbit - lowbit))) << lowbit);
    val.p64bit = ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x" FMT_LL "x");
    }
}

// Unsigned 64 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit64u* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT64U, BX_MAX_BIT64U, *ptr_to_real_val, 1)
{
    this->varsize = 64;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT64U >> (63 - (highbit - lowbit))) << lowbit);
    val.p64bit = (Bit64s*)ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x" FMT_LL "x");
    }
}

// Signed 32 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit32s* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT32S, BX_MAX_BIT32S, *ptr_to_real_val, 1)
{
    this->varsize = 32;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT32S >> (31 - (highbit - lowbit))) << lowbit);
    val.p32bit = ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x%08x");
    }
}

// Unsigned 32 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit32u* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT32U, BX_MAX_BIT32U, *ptr_to_real_val, 1)
{
    this->varsize = 32;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT32U >> (31 - (highbit - lowbit))) << lowbit);
    val.p32bit = (Bit32s*)ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x%08x");
    }
}

// Signed 16 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit16s* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT16S, BX_MAX_BIT16S, *ptr_to_real_val, 1)
{
    this->varsize = 16;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT16S >> (15 - (highbit - lowbit))) << lowbit);
    val.p16bit = ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x%04x");
    }
}

// Unsigned 16 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit16u* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT16U, BX_MAX_BIT16U, *ptr_to_real_val, 1)
{
    this->varsize = 16;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT16U >> (15 - (highbit - lowbit))) << lowbit);
    val.p16bit = (Bit16s*)ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x%04x");
    }
}

// Signed 8 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit8s* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT8S, BX_MAX_BIT8S, *ptr_to_real_val, 1)
{
    this->varsize = 8;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT8S >> (7 - (highbit - lowbit))) << lowbit);
    this->mask = (1 << (highbit - lowbit)) - 1;
    val.p8bit = ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x%02x");
    }
}

// Unsigned 8 bit
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    Bit8u* ptr_to_real_val,
    int base,
    Bit8u highbit,
    Bit8u lowbit)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT8U, BX_MAX_BIT8U, *ptr_to_real_val, 1)
{
    this->varsize = 8;
    this->lowbit = lowbit;
    this->mask = ((BX_MAX_BIT8U >> (7 - (highbit - lowbit))) << lowbit);
    val.p8bit = (Bit8s*)ptr_to_real_val;
    if (base == BASE_HEX) {
        this->base = base;
        set_format("0x%02x");
    }
}

// Float (floating point)
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    float* ptr_to_real_val)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT64U, BX_MAX_BIT64U, 0, 1)
{
    this->varsize = 32;
    this->lowbit = 0;
    this->mask = BX_MAX_BIT32U;
    val.pfloat = ptr_to_real_val;
    this->base = BASE_FLOAT;
}

// Double (floating point)
bx_shadow_num_c::bx_shadow_num_c(bx_param_c* parent,
    const char* name,
    double* ptr_to_real_val)
    : bx_param_num_c(parent, name, NULL, NULL, BX_MIN_BIT64U, BX_MAX_BIT64U, 0, 1)
{
    this->varsize = 64;
    this->lowbit = 0;
    this->mask = BX_MAX_BIT64U;
    val.pdouble = ptr_to_real_val;
    this->base = BASE_DOUBLE;
}

bx_shadow_filedata_c::bx_shadow_filedata_c(bx_param_c* parent,
    const char* name, FILE** scratch_file_ptr_ptr)
    : bx_param_c(SIM->gen_param_id(), name, "")
{
    set_type(BXT_PARAM_FILEDATA);
    this->scratch_fpp = scratch_file_ptr_ptr;
    this->save_handler = NULL;
    this->restore_handler = NULL;
    if (parent) {
//assert        BX_ASSERT(parent->get_type() == BXT_LIST);
        this->parent = (bx_list_c*)parent;
        this->parent->add(this);
    }
}

int bx_param_c::get_param_path(char* path_out, int maxlen)
{
    if ((get_parent() == NULL) || (get_parent() == root_param)) {
        // Start with an empty string.
        // Never print the name of the root param.
        path_out[0] = 0;
    }
    else {
        // build path of the parent, add a period, add path of this node
        if (get_parent()->get_param_path(path_out, maxlen) > 0) {
            strncat(path_out, ".", maxlen);
        }
    }
    strncat(path_out, name, maxlen);
    return strlen(path_out);
}

bool bx_param_string_c::isempty() const
{
    return (strlen(val) == 0) || !strcmp(val, "none");
}

Bit64s bx_shadow_num_c::get64()
{
    Bit64u current = 0;
    switch (varsize) {
    case 8: current = *(val.p8bit);  break;
    case 16: current = *(val.p16bit);  break;
    case 32: current = *(val.p32bit);  break;
    case 64: current = *(val.p64bit);  break;
//panic    default: BX_PANIC(("unsupported varsize %d", varsize));
    }
    current = (current >> lowbit) & mask;
    if (handler) {
        // the handler can decide what value to return and/or do some side effect
        return (*handler)(this, 0, current) & mask;
    }
    else {
        // just return the value
        return current;
    }
}

Bit64s bx_shadow_bool_c::get64()
{
    if (handler) {
        // the handler can decide what value to return and/or do some side effect
        return (*handler)(this, 0, (Bit64s) * (val.pbool));
    }
    else {
        // just return the value
        return (Bit64s) * (val.pbool);
    }
}

void bx_shadow_bool_c::set(Bit64s newval)
{
    *(val.pbool) = (newval != 0);
    if (handler) {
        // the handler can override the new value and/or perform some side effect
        (*handler)(this, 1, (Bit64s)newval);
    }
}

void bx_shadow_num_c::set(Bit64s newval)
{
    Bit64u tmp = 0;
//同下    if (((newval < min) || (newval > max)) && (min != BX_MIN_BIT64S) && ((Bit64u)max != BX_MAX_BIT64U))
//panic        BX_PANIC(("numerical parameter %s was set to " FMT_LL "d, which is out of range " FMT_LL "d to " FMT_LL "d", get_name(), newval, min, max));
    switch (varsize) {
    case 8:
        tmp = *(val.p8bit) & ~(mask << lowbit);
        tmp |= (newval & mask) << lowbit;
        *(val.p8bit) = (Bit8s)tmp;
        break;
    case 16:
        tmp = *(val.p16bit) & ~(mask << lowbit);
        tmp |= (newval & mask) << lowbit;
        *(val.p16bit) = (Bit16s)tmp;
        break;
    case 32:
        tmp = *(val.p32bit) & ~(mask << lowbit);
        tmp |= (newval & mask) << lowbit;
        *(val.p32bit) = (Bit32s)tmp;
        break;
    case 64:
        tmp = *(val.p64bit) & ~(mask << lowbit);
        tmp |= (newval & mask) << lowbit;
        *(val.p64bit) = (Bit64s)tmp;
        break;
//同下    default:
//panic        BX_PANIC(("unsupported varsize %d", varsize));
    }
    if (handler) {
        // the handler can override the new value and/or perform some side effect
        (*handler)(this, 1, tmp);
    }
}

void bx_shadow_num_c::reset()
{
//panic    BX_PANIC(("reset not supported on bx_shadow_num_c yet"));
}

void bx_param_num_c::set(Bit64s newval)
{
    if (!enabled && SIM->get_ci_started()) return;

    if (handler) {
        // the handler can override the new value and/or perform some side effect
        val.number = (*handler)(this, 1, newval);
    }
    else {
        // just set the value.  This code does not check max/min.
        val.number = newval;
    }
    if (restore_handler) {
        val.number = newval;
        (*restore_handler)(sr_devptr, this, newval);
    }
//同下    if ((val.number < min || val.number > max) && (Bit64u)max != BX_MAX_BIT64U)
//panic        BX_PANIC(("numerical parameter '%s' was set to " FMT_LL "d, which is out of range " FMT_LL "d to " FMT_LL "d", get_name(), val.number, min, max));
    if (dependent_list != NULL) update_dependents();
}

void bx_param_num_c::set_enabled(bool en)
{
    // The enable handler may wish to allow/disallow the action
    if (enable_handler) {
        en = (*enable_handler)(this, en);
    }
    bx_param_c::set_enabled(en);
    update_dependents();
}

void bx_param_num_c::dump_param(FILE* fp)
{
    char tmpstr[BX_PATHNAME_LEN + 1];
    dump_param(tmpstr, BX_PATHNAME_LEN, 0);
    fputs(tmpstr, fp);
}

int bx_param_num_c::dump_param(char* buf, int len, bool dquotes)
{
    Bit64s value = get64();
    if (get_base() == BASE_DOUBLE) {
        double f2value;
        memcpy(&f2value, &value, sizeof(double));
        snprintf(buf, len, "%f", f2value);
    }
    else if (get_base() == BASE_FLOAT) {
        float f1value;
        memcpy(&f1value, &value, sizeof(float));
        snprintf(buf, len, "%f", f1value);
    }
    else if (get_base() == BASE_DEC) {
        if (get_min() >= BX_MIN_BIT64U) {
            if ((Bit64u)get_max() > BX_MAX_BIT32U) {
                snprintf(buf, len, FMT_LL"u", value);
            }
            else {
                snprintf(buf, len, "%u", (Bit32u)value);
            }
        }
        else {
            snprintf(buf, len, "%d", (Bit32s)value);
        }
    }
    else {
        if (get_format()) {
            snprintf(buf, len, get_format(), value);
        }
        else {
            if ((Bit64u)get_max() > BX_MAX_BIT32U) {
                snprintf(buf, len, "0x" FMT_LL "x", (Bit64u)value);
            }
            else {
                snprintf(buf, len, "0x%x", (Bit32u)value);
            }
        }
    }

    return strlen(buf);
}

void bx_param_bool_c::dump_param(FILE* fp)
{
    fprintf(fp, "%s", get() ? "true" : "false");
}

int bx_param_bool_c::dump_param(char* buf, int len, bool dquotes)
{
    snprintf(buf, len, "%s", get() ? "true" : "false");
    return strlen(buf);
}

int bx_param_num_c::parse_param(const char* ptr)
{
    if (ptr != NULL) {
        Bit64u value;
        if (get_base() == BASE_DOUBLE) {
            double f2value = strtod(ptr, NULL);
            memcpy(&value, &f2value, sizeof(double));
            set(value);
        }
        else if (get_base() == BASE_FLOAT) {
            float f1value = (float)strtod(ptr, NULL);
            memcpy(&value, &f1value, sizeof(float));
            set(value);
        }
        else if ((ptr[0] == '0') && (ptr[1] == 'x')) {
            set(strtoull(ptr, NULL, 16));
        }
        else {
            if (ptr[strlen(ptr) - 1] == 'K') {
                set(1000 * strtoull(ptr, NULL, 10));
            }
            else if (ptr[strlen(ptr) - 1] == 'M') {
                set(1000000 * strtoull(ptr, NULL, 10));
            }
            else {
                set(strtoull(ptr, NULL, 10));
            }
        }
        return 1;
    }

    return 0;
}

int bx_param_bool_c::parse_param(const char* ptr)
{
    if (ptr != NULL) {
        if (!strcmp(ptr, "0") || !stricmp(ptr, "false")) {
            set(0); return 1;
        }
        if (!strcmp(ptr, "1") || !stricmp(ptr, "true")) {
            set(1); return 1;
        }
    }

    return 0;
}

void bx_list_c::reset()
{
    bx_listitem_t* temp = list;
    while (temp != NULL) {
        temp->param->reset();
        temp = temp->next;
    }
}

void bx_list_c::set_runtime_param(bool val)
{
    runtime_param = val;
    if (runtime_param) {
        for (bx_listitem_t* item = list; item; item = item->next) {
            item->param->set_runtime_param(1);
        }
    }
}

void bx_list_c::clear()
{
    bx_listitem_t* temp = list, * next;
    while (temp != NULL) {
        if (temp->param->get_parent() == this) {
            delete temp->param;
        }
        next = temp->next;
        delete temp;
        temp = next;
    }
    list = NULL;
    size = 0;
}

void bx_list_c::remove(const char* name)
{
    bx_listitem_t* item, * prev = NULL;

    for (item = list; item; item = item->next) {
        bx_param_c* p = item->param;
        if (!stricmp(name, p->get_name())) {
            if (p->get_parent() == this) {
                delete p;
            }
            if (prev == NULL) {
                list = item->next;
            }
            else {
                prev->next = item->next;
            }
            delete item;
            size--;
            break;
        }
        else {
            prev = item;
        }
    }
}

void bx_param_num_c::update_dependents()
{
    if (dependent_list) {
        int en = val.number && enabled;
        for (int i = 0; i < dependent_list->get_size(); i++) {
            bx_param_c* param = dependent_list->get(i);
            if (param != this)
                param->set_enabled(en);
        }
    }
}

bx_param_c* bx_list_c::get(int index)
{
//assert    BX_ASSERT(index >= 0 && index < size);
    int i = 0;
    bx_listitem_t* temp = list;
    while (temp != NULL) {
        if (i == index) {
            return temp->param;
        }
        temp = temp->next;
        i++;
    }
    return NULL;
}
