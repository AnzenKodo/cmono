//~ ak: Includes
//=============================================================================

//- ak: headers
#include "../base/base_include.h"
#include "../os/os_include.h"
#include "./metadesk.h"
#include "./metadesk_gen.h"
#include "./metadesk_app.h"
#include "../image/image.h"

//- ak: implementation
#include "../base/base_include.c"
#include "../os/os_include.c"
#include "./metadesk.c"
#include "./metadesk_gen.c"
#include "../image/image.c"

internal bool mdg_dir_ensure(Str8 path)
{
    while (path.length > 1 && (path.cstr[path.length - 1] == '/' || path.cstr[path.length - 1] == '\\'))
    {
        path.length -= 1;
    }
    if (path.length == 0)
    {
        return false;
    }
    if (fs_dir_exists(path))
    {
        return true;
    }
    Str8 parent = str8_chop_last_slash(path);
    if (parent.length > 0 && parent.length < path.length)
    {
        if (!mdg_dir_ensure(parent))
        {
            return false;
        }
    }
    return fs_dir_make(path) || fs_dir_exists(path);
}

internal Str8 src_path_from_file_path(Str8 file_path, Str8_Array src_paths)
{
    Str8 result = str8("");
    for (size_t i = 0; i < src_paths.length; i += 1)
    {
        Str8 root = src_paths.v[i];
        if (file_path.length >= root.length && root.length > result.length)
        {
            Str8 prefix = str8_prefix(file_path, root.length);
            if (str8_match(prefix, root, 0))
            {
                if (file_path.length == root.length ||
                        file_path.cstr[root.length] == '/' ||
                        file_path.cstr[root.length] == '\\')
                {
                    result = root;
                }
            }
        }
    }
    return result;
}

internal int64_t base_main(void)
{
    Arena *arena = arena_alloc();
    Str8_Array src_paths = STRUCT_ZERO;
    Str8 defulat_gen_dirname = str8("generated");
    
    //- ak: Command Line ======================================================
    flags_init();
     
    Flags_Option *option = NULL;
    option = flags_option_str(str8("gen-dir"), &defulat_gen_dirname, defulat_gen_dirname, str8("Set generated directory name"));
    bool help = false;
    option = flags_option_bool(str8("help"), &help, help, str8("Print help message"));
    flags_add_option_shortname(option, str8("h"));
    bool version = false;
    option = flags_option_bool(str8("version"), &version, version, str8("Print version message"));
    flags_add_option_shortname(option, str8("v"));
    
    Flags_Arg *arg = flags_arg_str_arr(&src_paths, &src_paths);
    flags_make_arg_required(arg);
    
    Str8_Array *args = process_args_get();
    Str8 desc = str8("MetaDesk: metaprogramming metaprogramming generator for mdesk files.");
    Str8 usage = str8("[OPTION] <PATH>");
    if (!flags_parse(args))
    {
        flags_print_error();
        fmt_print(str8("\n"));
        flags_print_help(desc, usage);
        return 1;
    }
    if (help)
    {
        flags_print_help(desc, usage);
        return 0;
    }
    
    //- ak: initialization ====================================================
    for (size_t i = 0; i < src_paths.length; i += 1)
    {
        if (str8_ends_with(src_paths.v[i], str8("/")) ||
                str8_ends_with(src_paths.v[i], str8("\\")))
        {
            src_paths.v[i] = str8_chop_last_slash(src_paths.v[i]);
        }
    }
    Str8 ext_name = str8("mdesk");
    MDG_Msg_List msgs = STRUCT_ZERO;
    MDG_State *state = mdg_state_init(256, arena);
    Log *log = log_alloc();
    log_trace_level_set(log, Log_Level_Info);
    Str8 info_prefix = log_level_string_get(Log_Level_Info);
    
    //- ak: collect file paths ================================================
    Str8_List file_paths = STRUCT_ZERO;
    fmt_printf("%-*s Searching ", str8_varg(info_prefix));
    for (size_t i = 0; i < src_paths.length; i += 1)
    {
        fmt_printf("'%s8' ", src_paths.v[i]);
    }
    fmt_print(str8("..."));
    {
        typedef struct Dir Dir;
        struct Dir
        {
            Dir *next;
            Str8 src_path;
        };
        Dir *first_dir = NULL;
        Dir *last_dir = NULL;
        for (size_t i = 0; i < src_paths.length; i += 1)
        {
            Dir *next_dir = arena_push(arena, Dir, 1);
            next_dir->src_path = src_paths.v[i];
            SLLQueuePush(first_dir, last_dir, next_dir);
        }
        for (Dir *dir = first_dir; dir != NULL; dir = dir->next)
        {
            Fs_Walk *walk = fs_walk_begin(arena, dir->src_path, 0);
            for (Fs_Info info = STRUCT_ZERO; fs_walk_next(arena, walk, &info);)
            {
                Str8 file_path = str8f(arena, "%.*s/%.*s", str8_varg(dir->src_path), str8_varg(info.name));
                if (info.props.flags & Fs_File_Property_Flag_IsFolder)
                {
                    Dir *next_dir = arena_push(arena, Dir, 1);
                    SLLQueuePush(first_dir, last_dir, next_dir);
                    next_dir->src_path = file_path;
                }
                else
                {
                    str8_list_push(arena, &file_paths, file_path);
                }
            }
            fs_walk_end(walk);
        }
    }
    fmt_printfln(" %zu directory found", file_paths.length);
    
    //- ak: parse all metatable files =========================================
    fmt_printf("%-*s Parsing metatable...", str8_varg(info_prefix));
    MDG_ParsedFile_List parses = STRUCT_ZERO;
    {
        for (Str8_Node *node = file_paths.first; node != NULL; node = node->next)
        {
            Str8 file_path = node->str;
            Str8 file_ext = str8_skip_last_dot(file_path);
            if (str8_match(file_ext, ext_name, 0))
            {
                Str8 source = str8_from_u8array(fs_read_data_from_file_path(file_path, arena));
                MD_Parse parse = md_parse_from_string(source, file_path, arena);
                for (MD_Msg *m = parse.msgs.first; m != NULL; m = m->next)
                {
                    Log_Level msg_level = Log_Level_Trace;
                    switch (m->level)
                    {
                        case MD_Msg_Level_None:  {}break;
                        case MD_Msg_Level_Info:  {msg_level = Log_Level_Info;}break;
                        case MD_Msg_Level_Debug: {msg_level = Log_Level_Debug;}break;
                        case MD_Msg_Level_Warn:  {msg_level = Log_Level_Warn;}break;
                        case MD_Msg_Level_Error: {msg_level = Log_Level_Error;}break;
                    }
                    Txt_Pt pt = str8_offset_to_txt_pt(source, m->node->src_offset);
                    MDG_Msg dst_m = {msg_level, pt, file_path, m->string};
                    mdg_msg_list_push(&msgs, &dst_m, arena);
                }
                MDG_ParsedFile_Node *parse_n = arena_push(arena, MDG_ParsedFile_Node, 1);
                SLLQueuePush(parses.first, parses.last, parse_n);
                parse_n->v.root = parse.root;
                parses.count += 1;
            }
        }
    }
    fmt_printfln(" %zu .%.*s files parsed", parses.count, str8_varg(ext_name));
    
    //- ak: gather tables =====================================================
    MDG_Map table_grid_map = mdg_map_push(1024, arena);
    MDG_Map table_col_map = mdg_map_push(1024, arena);
    size_t table_count = 0;
    fmt_printf("%-*s Gathering tables...", str8_varg(info_prefix));
    {
        for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
        {
            MD_Node *file = node->v.root;
            for (MD_Node *n = file->first; !md_node_is_nil(n); n = n->next)
            {
                MD_Node *table_tag = md_tag_from_string(n, str8("table"), 0);
                if (!md_node_is_nil(table_tag))
                {
                    MDG_Node_Grid *table = arena_push(arena, MDG_Node_Grid, 1);
                    MDG_Column_Desc_Array *col_descs = arena_push(arena, MDG_Column_Desc_Array, 1);
                    *table = mdg_node_grid_make_from_node(n, arena);
                    *col_descs = mdg_column_desc_array_from_tag(table_tag, arena);
                    mdg_map_insert_ptr(&table_grid_map, n->string, table, arena);
                    mdg_map_insert_ptr(&table_col_map, n->string, col_descs, arena);
                    table_count += 1;
                }
            }
        }
    }
    fmt_printfln(" %zu tables found", table_count);
    
    //- ak: gather layer options ==============================================
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
        MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
        layer->src_path = file->string;
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            if (md_node_has_tag(md_node, str8("option"), 0))
            {
                if (str8_match(md_node->string, str8("library"), 0))
                {
                    layer->is_library = 1;
                }
            }
            if (md_node_has_tag(md_node, str8("gen_folder"), 0))
            {
                layer->gen_folder_name = md_node->string;
            }
            if (md_node_has_tag(md_node, str8("h_name"), 0))
            {
                layer->h_name_override = md_node->string;
            }
            if (md_node_has_tag(md_node, str8("c_name"), 0))
            {
                layer->c_name_override = md_node->string;
            }
            if (md_node_has_tag(md_node, str8("h_header"), 0))
            {
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_push(arena, &layer->h_header, n->str);
                    str8_list_push(arena, &layer->h_header, str8("\n"));
                }
            }
            if (md_node_has_tag(md_node, str8("h_footer"), 0))
            {
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_push(arena, &layer->h_footer, n->str);
                    str8_list_push(arena, &layer->h_footer, str8("\n"));
                }
            }
            if (md_node_has_tag(md_node, str8("c_header"), 0))
            {
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_push(arena, &layer->c_header, n->str);
                    str8_list_push(arena, &layer->c_header, str8("\n"));
                }
            }
            if (md_node_has_tag(md_node, str8("c_footer"), 0))
            {
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_push(arena, &layer->c_footer, n->str);
                    str8_list_push(arena, &layer->c_footer, str8("\n"));
                }
            }
        }
    }
    
    //- ak: generate enums
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            MD_Node *tag = md_tag_from_string(md_node, str8("enum"), 0);
            if (!md_node_is_nil(tag))
            {
                Str8 enum_name = md_node->string;
                Str8 enum_member_prefix = enum_name;
                if (str8_match(str8_postfix(enum_name, 5), str8("Flags"), 0))
                {
                    enum_member_prefix = str8_chop(enum_name, 1);
                }
                Str8 enum_base_type_name = tag->first->string;
                Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
                MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                if (enum_base_type_name.size == 0)
                {
                    str8_list_pushf(arena, &layer->enums, "typedef enum %.*s\n{\n", str8_varg(enum_name));
                }
                else
                {
                    str8_list_pushf(arena, &layer->enums, "typedef %.*s %.*s;\n", str8_varg(enum_base_type_name), str8_varg(enum_name));
                    str8_list_pushf(arena, &layer->enums, "typedef enum %.*sEnum\n{\n", str8_varg(enum_name));
                }
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_pushf(arena, &layer->enums, "    %.*s_%.*s,\n", str8_varg(enum_member_prefix), str8_varg(n->str));
                }
                if (enum_base_type_name.size == 0)
                {
                    str8_list_pushf(arena, &layer->enums, "}\n%.*s;\n\n", str8_varg(enum_name));
                }
                else
                {
                    str8_list_pushf(arena, &layer->enums, "}\n%.*sEnum;\n\n", str8_varg(enum_name));
                }
            }
        }
    }
    
    //- ak: generate xlists
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            MD_Node *tag = md_tag_from_string(md_node, str8("xlist"), 0);
            if (!md_node_is_nil(tag))
            {
                Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
                MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                str8_list_pushf(arena, &layer->enums, "#define %.*s \\\n", str8_varg(md_node->string));
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_pushf(arena, &layer->enums, "X(%.*s)\\\n", str8_varg(n->str));
                }
                str8_list_push(arena, &layer->enums, str8("\n"));
            }
        }
    }
    
    //- ak: generate structs
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            if (md_node_has_tag(md_node, str8("struct"), 0))
            {
                Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
                MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                str8_list_pushf(arena, &layer->structs, "typedef struct %.*s %.*s;\n",
                    str8_varg(md_node->string), str8_varg(md_node->string));
                str8_list_pushf(arena, &layer->structs, "struct %.*s\n{\n", str8_varg(md_node->string));
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_pushf(arena, &layer->structs, "%.*s;\n", str8_varg(n->str));
                }
                str8_list_pushf(arena, &layer->structs, "};\n\n");
            }
        }
    }
    
    //- ak: generate data tables
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            MD_Node *tag = md_tag_from_string(md_node, str8("data"), 0);
            if (!md_node_is_nil(tag))
            {
                Str8 element_type = tag->first->string;
                Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
                MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                if (!md_node_has_tag(md_node, str8("c_file"), 0))
                {
                    str8_list_pushf(arena, &layer->h_tables, "extern %.*s %.*s[%zu];\n",
                        str8_varg(element_type), str8_varg(md_node->string), gen_strings.length);
                }
                str8_list_pushf(arena, &layer->c_tables, "%.*s %.*s[%zu] =\n{\n",
                    str8_varg(element_type), str8_varg(md_node->string), gen_strings.length);
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_pushf(arena, &layer->c_tables, "    %.*s,\n", str8_varg(n->str));
                }
                str8_list_push(arena, &layer->c_tables, str8("};\n\n"));
            }
        }
    }
            
    //- ak: generate enum -> string mapping functions
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            MD_Node *tag = md_tag_from_string(md_node, str8("enum2string_switch"), 0);
            if (!md_node_is_nil(tag))
            {
                Str8 enum_type = tag->first->string;
                Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
                MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                str8_list_pushf(arena, &layer->h_functions, "internal Str8 %.*s(%.*s v);\n",
                    str8_varg(md_node->string), str8_varg(enum_type));
                str8_list_pushf(arena, &layer->c_functions, "internal Str8\n%.*s(%.*s v)\n{\n",
                    str8_varg(md_node->string), str8_varg(enum_type));
                str8_list_pushf(arena, &layer->c_functions, "Str8 result = str8(\"<Unknown %.*s>\");\n", str8_varg(enum_type));
                str8_list_pushf(arena, &layer->c_functions, "switch(v)\n");
                str8_list_pushf(arena, &layer->c_functions, "{\n");
                str8_list_pushf(arena, &layer->c_functions, "default:{}break;\n");
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    str8_list_pushf(arena, &layer->c_functions, "%.*s;\n", str8_varg(n->str));
                }
                str8_list_pushf(arena, &layer->c_functions, "}\n");
                str8_list_pushf(arena, &layer->c_functions, "return result;\n");
                str8_list_pushf(arena, &layer->c_functions, "}\n\n");
            }
        }
    }
    
    //- ak: generate catch-all generations
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            MD_Node *tag = md_tag_from_string(md_node, str8("gen"), 0);
            if (!md_node_is_nil(tag))
            {
                Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
                MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
                bool prefer_c_file = md_node_has_tag(md_node, str8("c_file"), 0);
                Str8_List *out = prefer_c_file ? &layer->c_catchall : &layer->h_catchall;
                if (tag->first->string.size == 0)
                {
                }
                else if (str8_match(tag->first->string, str8("enums"), 0))
                {
                    out = &layer->enums;
                }
                else if (str8_match(tag->first->string, str8("structs"), 0))
                {
                    out = &layer->structs;
                }
                else if (str8_match(tag->first->string, str8("functions"), 0))
                {
                    out = prefer_c_file ? &layer->c_functions : &layer->h_functions;
                }
                else if (str8_match(tag->first->string, str8("tables"), 0))
                {
                    out = prefer_c_file ? &layer->c_tables : &layer->h_tables;
                }
                Str8_List gen_strings = mdg_str_list_from_table_gen(table_grid_map, table_col_map, str8(""), md_node, arena);
                for (Str8_Node *n = gen_strings.first; n != NULL; n = n->next)
                {
                    Str8 trimmed = str8_skip_chop_whitespace(n->str);
                    str8_list_push(arena, out, trimmed);
                    str8_list_push(arena, out, str8("\n"));
                }
            }
        }
    }
    
    //- ak: gather & generate all embeds
    size_t wrap_size = 64;
    for (MDG_ParsedFile_Node *node = parses.first; node != NULL; node = node->next)
    {
        MD_Node *file = node->v.root;
        Str8 src_path = src_path_from_file_path(file->string, src_paths);
        for (MD_Node *md_node = file->first; !md_node_is_nil(md_node); md_node = md_node->next)
        {
            Str8 layer_key = mdg_layer_key_from_path(file->string, src_path, arena);
            MDG_Layer *layer = mdg_layer_from_key(state, layer_key, arena);
            Str8 variable_name = md_node->string;
            Str8 data_path = md_node->first->string;
            if (md_node->flags & MD_Node_Flag_StringDoubleQuote)
            {
                variable_name = mdg_c_variable_from_filename(md_node->string, arena);
                data_path = md_node->string;
            }
            
            if (md_node_has_tag(md_node, str8("embed_string"), 0))
            {
                Str8 embed_string = mdg_c_string_literal_from_multiline_string(md_node->first->string, arena);
                str8_list_pushf(arena, &layer->h_tables, "read_only global Str8 %s8 =\nstr8_comp(\n", md_node->string);
                str8_list_push (arena, &layer->h_tables, embed_string);
                str8_list_pushf(arena, &layer->h_tables, ");\n\n");
            }
            else if (md_node_has_tag(md_node, str8("embed_file"), 0))
            {
                U8Array array = fs_read_data_from_file_path(data_path, arena);
                Str8 embed_string = mdg_c_array_literal_contents_from_u8array(array, wrap_size, arena);
                str8_list_pushf(arena, &layer->h_tables,
                    "read_only global uint8_t %s8__file__data[] =\n{\n", variable_name);
                str8_list_push (arena, &layer->h_tables, embed_string);
                str8_list_pushf(arena, &layer->h_tables, "};\n\n");
                str8_list_pushf(arena, &layer->h_tables, "read_only global U8Array %s8__file = {%s8__file__data, sizeof(%s8__file__data), sizeof(%s8__file__data)};\n\n", variable_name, variable_name, variable_name, variable_name);
            }
            else if (md_node_has_tag(md_node, str8("embed_img"), 0))
            {
                Img image = img_load(data_path, arena);
                U8Array array = u8array_from_img(image);
                Str8 embed_string = mdg_c_array_literal_contents_from_u8array(array, wrap_size, arena);
                str8_list_pushf(arena, &layer->h_tables, "read_only global uint8_t %s8__img__data[] =\n{\n", variable_name);
                str8_list_push (arena, &layer->h_tables, embed_string);
                str8_list_pushf(arena, &layer->h_tables, "};\n\n");
                str8_list_pushf(arena, &layer->h_tables, "read_only global Img %s8__img = { %s8__img__data, %zu, %zu, (Img_Format)%d };\n\n", variable_name, variable_name, image.width, image.height, image.format);
            }
            else if (md_node_has_tag(md_node, str8("embed_audio"), 0))
            {
                Txt_Pt pt = STRUCT_ZERO;
                MDG_Msg dst_m = {Log_Level_Warn, pt, file->string, str8("@embed_audio is disabled (std/audio is not linked)")};
                mdg_msg_list_push(&msgs, &dst_m, arena);
            }
        }
    }
    
    //- ak: write all layer output files ======================================
    log_trace(log, Log_Level_Info, FILE_PATH, LINE_NUMBER, str8("Generating layer code:"));
    for (size_t slot_idx = 0; slot_idx < state->slots_count; slot_idx += 1)
    {
        MDG_Layer_Slot *slot = &state->slots[slot_idx];
        for (MDG_Layer_Node *mdg_layer_node = slot->first; mdg_layer_node != NULL; mdg_layer_node = mdg_layer_node->next)
        {
            MDG_Layer *layer = &mdg_layer_node->v;
            Str8 root_src_path = src_path_from_file_path(layer->src_path, src_paths);
            Str8 layer_generated_folder = STRUCT_ZERO;
            if (layer->gen_folder_name.size != 0)
            {
                Str8 gen_folder = layer->gen_folder_name;
                layer_generated_folder = str8f(arena, "%.*s/%.*s", str8_varg(root_src_path), str8_varg(gen_folder));
            }
            else
            {
                Str8 gen_folder = defulat_gen_dirname;
                layer_generated_folder = str8f(arena, "%.*s/%.*s/%.*s", str8_varg(root_src_path), str8_varg(layer->key), str8_varg(gen_folder));
            }
            if (mdg_dir_ensure(layer_generated_folder))
            {
                Str8_List layer_key_parts = str8_split_path(arena, layer->key);
                Str_Join join = STRUCT_ZERO;
                join.sep = str8("_");
                Str8 layer_key_filename = str8_list_join(arena, &layer_key_parts, &join);
                Str8 layer_key_filename_upper = upper_from_str8(layer_key_filename, arena);
                Str8 h_path = str8f(arena, "%.*s/%.*s.meta.h", str8_varg(layer_generated_folder), str8_varg(layer_key_filename));
                Str8 c_path = str8f(arena, "%.*s/%.*s.meta.c", str8_varg(layer_generated_folder), str8_varg(layer_key_filename));
                if (layer->h_name_override.size != 0)
                {
                    h_path = str8f(arena, "%.*s/%.*s", str8_varg(layer_generated_folder), str8_varg(str8_skip_last_slash(layer->h_name_override)));
                }
                if (layer->c_name_override.size != 0)
                {
                    c_path = str8f(arena, "%.*s/%.*s", str8_varg(layer_generated_folder), str8_varg(str8_skip_last_slash(layer->c_name_override)));
                }
                {
                    Fs_File h_file = fs_file_open(h_path, Fs_Access_Flag_Write);
                    if (layer->h_header.first == NULL)
                    {
                        fmt_fprintfln(h_file, "//- GENERATED CODE\n");
                        fmt_fprintfln(h_file, "#ifndef %.*s_META_H", str8_varg(layer_key_filename_upper));
                        fmt_fprintfln(h_file, "#define %.*s_META_H\n", str8_varg(layer_key_filename_upper));
                    }
                    else for (Str8_Node *n = layer->h_header.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(h_file, n->str);
                    }
                    for (Str8_Node *n = layer->enums.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(h_file, n->str);
                    }
                    for (Str8_Node *n = layer->structs.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(h_file, n->str);
                    }
                    for (Str8_Node *n = layer->h_catchall.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(h_file, n->str);
                    }
                    for (Str8_Node *n = layer->h_functions.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(h_file, n->str);
                    }
                    if (layer->h_tables.first != NULL)
                    {
                        if (!layer->is_library)
                        {
                            fmt_fprintf(h_file, "C_LINKAGE_BEGIN\n");
                        }
                        for (Str8_Node *n = layer->h_tables.first; n != NULL; n = n->next)
                        {
                            fmt_fprint(h_file, n->str);
                        }
                        fmt_fprintf(h_file, "\n");
                        if (!layer->is_library)
                        {
                            fmt_fprintf(h_file, "C_LINKAGE_END\n\n");
                        }
                    }
                    if (layer->h_footer.first == NULL)
                    {
                        fmt_fprintf(h_file, "#endif // %.*s_META_H\n", str8_varg(layer_key_filename_upper));
                    }
                    else for (Str8_Node *n = layer->h_footer.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(h_file, n->str);
                    }
                    fs_file_close(h_file);
                }
                {
                    Fs_File c_file = fs_file_open(c_path, Fs_Access_Flag_Write);
                    if (layer->c_header.first == NULL)
                    {
                        fmt_fprintfln(c_file, "//- GENERATED CODE\n");
                    }
                    else for (Str8_Node *n = layer->c_header.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(c_file, n->str);
                    }
                    for (Str8_Node *n = layer->c_catchall.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(c_file, n->str);
                    }
                    if (layer->c_tables.first != NULL)
                    {
                        if (!layer->is_library)
                        {
                            fmt_fprintfln(c_file, "C_LINKAGE_BEGIN");
                        }
                        for (Str8_Node *n = layer->c_tables.first; n != NULL; n = n->next)
                        {
                            fmt_fprint(c_file, n->str);
                        }
                        if (!layer->is_library)
                        {
                            fmt_fprintfln(c_file, "C_LINKAGE_END\n");
                        }
                    }
                    for (Str8_Node *n = layer->c_functions.first; n != NULL; n = n->next)
                    {
                        fmt_fprint(c_file, n->str);
                    }
                    if (layer->c_footer.first != NULL)
                    {
                        for (Str8_Node *n = layer->c_footer.first; n != NULL; n = n->next)
                        {
                            fmt_fprint(c_file, n->str);
                        }
                    }
                    fs_file_close(c_file);
                }
                log_tracef(log, Log_Level_Info, FILE_PATH, LINE_NUMBER, "    %.*s", str8_varg(layer->src_path));
                log_tracef(log, Log_Level_Info, FILE_PATH, LINE_NUMBER, "        ├─ %.*s", str8_varg(c_path));
                log_tracef(log, Log_Level_Info, FILE_PATH, LINE_NUMBER, "        └─ %.*s", str8_varg(h_path));
            }
        }
    }
    
    //- ak: write out all messages to stderr ==================================
    for (MDG_Msg_Node *node = msgs.first; node != NULL; node = node->next)
    {
        MDG_Msg *msg = &node->v;
        Str8 level_str = log_level_string_get(msg->level);
        fmt_eprintf("%.*s:%ld:%ld %-*s %.*s\n",
            str8_varg(msg->file_path), msg->pt.line, msg->pt.column,
            str8_varg(level_str),
            str8_varg(msg->string));
    }
    log_free(log);
    return 0;
}
