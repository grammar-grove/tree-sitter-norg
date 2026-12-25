#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <wctype.h>

#include "tree_sitter/alloc.h"
#include "tree_sitter/parser.h"

enum TokenType
{
    NONE,
    SPACE,
    WORD,
    CAPITALIZED_WORD,
    LINE_BREAK,
    PARAGRAPH_BREAK,
    ESCAPE_SEQUENCE,
    TRAILING_MODIFIER,

    DETACHED_MODIFIER_EXTENSION_BEGIN,
    MODIFIER_EXTENSION_DELIMITER,
    DETACHED_MODIFIER_EXTENSION_END,
    PRIORITY,
    TIMESTAMP,
    TODO_ITEM_UNDONE,
    TODO_ITEM_PENDING,
    TODO_ITEM_DONE,
    TODO_ITEM_ON_HOLD,
    TODO_ITEM_CANCELLED,
    TODO_ITEM_URGENT,
    TODO_ITEM_UNCERTAIN,
    TODO_ITEM_RECURRING,
    DUE_DATE,
    START_DATE,

    HEADING1,
    HEADING2,
    HEADING3,
    HEADING4,
    HEADING5,
    HEADING6,
    QUOTE1,
    QUOTE2,
    QUOTE3,
    QUOTE4,
    QUOTE5,
    QUOTE6,
    UNORDERED_LIST1,
    UNORDERED_LIST2,
    UNORDERED_LIST3,
    UNORDERED_LIST4,
    UNORDERED_LIST5,
    UNORDERED_LIST6,
    ORDERED_LIST1,
    ORDERED_LIST2,
    ORDERED_LIST3,
    ORDERED_LIST4,
    ORDERED_LIST5,
    ORDERED_LIST6,

    SINGLE_DEFINITION,
    MULTI_DEFINITION,
    MULTI_DEFINITION_SUFFIX,
    SINGLE_FOOTNOTE,
    MULTI_FOOTNOTE,
    MULTI_FOOTNOTE_SUFFIX,
    SINGLE_TABLE_CELL,
    MULTI_TABLE_CELL,
    MULTI_TABLE_CELL_SUFFIX,

    STRONG_PARAGRAPH_DELIMITER,
    WEAK_PARAGRAPH_DELIMITER,
    HORIZONTAL_LINE,

    LINK_DESCRIPTION_BEGIN,
    LINK_DESCRIPTION_END,
    LINK_LOCATION_BEGIN,
    LINK_LOCATION_END,
    LINK_FILE_BEGIN,
    LINK_FILE_END,
    LINK_FILE_TEXT,
    LINK_TARGET_URL,
    LINK_TARGET_LINE_NUMBER,
    LINK_TARGET_WIKI,
    LINK_TARGET_GENERIC,
    LINK_TARGET_EXTERNAL_FILE,
    LINK_TARGET_TIMESTAMP,
    LINK_TARGET_DEFINITION,
    LINK_TARGET_FOOTNOTE,
    LINK_TARGET_HEADING1,
    LINK_TARGET_HEADING2,
    LINK_TARGET_HEADING3,
    LINK_TARGET_HEADING4,
    LINK_TARGET_HEADING5,
    LINK_TARGET_HEADING6,

    TIMESTAMP_DATA,
    PRIORITY_DATA,
    TAG_DELIMITER,

    MACRO_TAG,
    MACRO_TAG_END,
    RANGED_TAG,
    RANGED_TAG_END,
    RANGED_VERBATIM_TAG,
    RANGED_VERBATIM_TAG_END,

    INFIRM_TAG,
    WEAK_CARRYOVER,
    STRONG_CARRYOVER,

    LINK_MODIFIER,
    INTERSECTING_MODIFIER,

    ATTACHED_MODIFIER_BEGIN,
    ATTACHED_MODIFIER_END,

    BOLD_OPEN,
    BOLD_CLOSE,
    ITALIC_OPEN,
    ITALIC_CLOSE,
    STRIKETHROUGH_OPEN,
    STRIKETHROUGH_CLOSE,
    UNDERLINE_OPEN,
    UNDERLINE_CLOSE,
    SPOILER_OPEN,
    SPOILER_CLOSE,
    SUPERSCRIPT_OPEN,
    SUPERSCRIPT_CLOSE,
    SUBSCRIPT_OPEN,
    SUBSCRIPT_CLOSE,
    VERBATIM_OPEN,
    VERBATIM_CLOSE,
    INLINE_COMMENT_OPEN,
    INLINE_COMMENT_CLOSE,
    INLINE_MATH_OPEN,
    INLINE_MATH_CLOSE,
    INLINE_MACRO_OPEN,
    INLINE_MACRO_CLOSE,

    FREE_FORM_MODIFIER_OPEN,
    FREE_FORM_MODIFIER_CLOSE,

    INLINE_LINK_TARGET_OPEN,
    INLINE_LINK_TARGET_CLOSE,

    SLIDE,
    INDENT_SEGMENT,

    DANGLING_STRONG_CARRYOVER,
    DANGLING_WEAK_CARRYOVER,
};

enum TagType
{
    TAG_NONE = 1,
    TAG_ON_REGULAR = 2,
    TAG_IN_REGULAR = 3,
    TAG_ON_VERBATIM = 4,
    TAG_IN_VERBATIM = 5,
};

#define IS_TAG_ON_LINE(ctx) ((ctx) != TAG_NONE && ((ctx) % 2) == 0)
#define MODIFIER_INDEX(tok) (((tok) - BOLD_OPEN) / 2)
#define MODIFIER_COUNT (MODIFIER_INDEX(INLINE_MACRO_OPEN) + 1)

// The kind of block the last line belongs to. The parser stays in such a block over a weak carryover, so the carryover
// applies only to an element of the same kind.
enum Block
{
    NO_BLOCK,
    PARAGRAPH,
    LIST,
    QUOTE,
    // After a line that closes a range: the parser may still be inside what holds it.
    CLOSED,
};

typedef struct
{
    TSLexer* lexer;
    int32_t previous;
    int32_t current;
    bool at_escaped_newline;
    bool in_tag_parameters;
    uint8_t block;
    uint8_t heading_level;
    bool consumed;
    enum TagType tag_context;
    size_t tag_level;
    bool in_link_location;
    enum TokenType last_token;
    size_t parsed_chars;
    bool active_modifiers[MODIFIER_COUNT];
    uint8_t modifier_run;
    uint16_t openers;
} Scanner;

#define EMIT(s, tok)                                         \
    do                                                       \
    {                                                        \
        (s)->lexer->result_symbol = (s)->last_token = (tok); \
        return true;                                         \
    } while (0)

static bool is_newline(int32_t c)
{
    return !c || c == '\n' || c == '\r';
}
static bool is_blank(int32_t c)
{
    return c && iswblank(c);
}

static bool is_detached_modifier_char(int32_t c)
{
    switch (c)
    {
    case '*':
    case '-':
    case '>':
    case '%':
    case '=':
    case '~':
    case '$':
    case '_':
    case '^':
    case '&':
    case '<':
    case ':':
        return true;
    default:
        return false;
    }
}

static bool look_up_attached_mod(int32_t c, enum TokenType* out)
{
    switch (c)
    {
    case '*':
        *out = BOLD_OPEN;
        return true;
    case '/':
        *out = ITALIC_OPEN;
        return true;
    case '-':
        *out = STRIKETHROUGH_OPEN;
        return true;
    case '_':
        *out = UNDERLINE_OPEN;
        return true;
    case '!':
        *out = SPOILER_OPEN;
        return true;
    case '`':
        *out = VERBATIM_OPEN;
        return true;
    case '^':
        *out = SUPERSCRIPT_OPEN;
        return true;
    case ',':
        *out = SUBSCRIPT_OPEN;
        return true;
    case '%':
        *out = INLINE_COMMENT_OPEN;
        return true;
    case '$':
        *out = INLINE_MATH_OPEN;
        return true;
    case '&':
        *out = INLINE_MACRO_OPEN;
        return true;
    default:
        return false;
    }
}

static bool is_attached_modifier_char(int32_t c)
{
    enum TokenType unused;
    return look_up_attached_mod(c, &unused);
}

static bool is_attribute_end(int32_t c)
{
    return !c || c == ')' || c == '`' || iswspace(c);
}

static void step(Scanner* s, bool is_skipped)
{
    s->previous = s->current;
    s->current = s->lexer->lookahead;
    s->at_escaped_newline = false;
    s->lexer->advance(s->lexer, is_skipped);

    // CR LF is one line ending.
    if (s->current == '\r' && s->lexer->lookahead == '\n')
    {
        s->current = '\n';
        s->lexer->advance(s->lexer, is_skipped);
    }
}

static void skip(Scanner* s)
{
    step(s, true);
}

static void advance(Scanner* s)
{
    s->consumed = true;
    step(s, false);
}

// TSLexer.get_column rereads the line from its start whenever the parser has moved the lexer, which makes a long
// line quadratic, so the start of a line is derived from the characters already scanned.
static bool is_at_line_start(const Scanner* s)
{
    return !s->current || s->current == '\n' || s->at_escaped_newline;
}

// used only for matching the "end" keyword in tags
static bool match_keyword(Scanner* s, const char* str)
{
    for (const char* p = str; *p; p++)
    {
        if ((int32_t)*p != s->lexer->lookahead)
            return false;
        advance(s);
    }
    return true;
}

static void reset_active_modifiers(Scanner* s)
{
    memset(s->active_modifiers, 0, sizeof(s->active_modifiers));
    s->openers = 0;
}

// The parser can keep a second reading open for every opening modifier and compares the whole trees to choose, which
// is quadratic. Past this many in one paragraph, further ones are text.
#define MAX_PARAGRAPH_OPENERS 500

static bool can_open_modifier(const Scanner* s)
{
    return s->openers < MAX_PARAGRAPH_OPENERS && !s->active_modifiers[MODIFIER_INDEX(VERBATIM_OPEN)] &&
           !s->active_modifiers[MODIFIER_INDEX(INLINE_MATH_OPEN)] &&
           !s->active_modifiers[MODIFIER_INDEX(INLINE_MACRO_OPEN)];
}

// Bounds every search for a closer, which keeps a line of unclosed openers linear.
#define CLOSER_SEARCH_LIMIT 1024

// Whether `first` followed by `second` comes up again before the paragraph ends, `first` not after a blank. With no
// `second`, `first` alone is looked for.
static bool finds_later(Scanner* s, int32_t first, int32_t second)
{
    TSLexer* lexer = s->lexer;
    const Scanner start = *s;
    bool found = false;
    bool blank_line = false;
    int32_t last = 0;

    for (unsigned i = 0; i < CLOSER_SEARCH_LIMIT && lexer->lookahead && !found; ++i)
    {
        int32_t c = lexer->lookahead;
        if (is_newline(c))
        {
            if (blank_line)
                break;
            blank_line = true;
        }
        else if (!iswspace(c))
            blank_line = false;
        advance(s);
        if (c == first)
            found = second ? lexer->lookahead == second : last && !iswspace(last);
        else if (c == '\\' && lexer->lookahead)
            advance(s);
        last = c;
    }

    *s = start;
    return found;
}

// The closing character of the verbatim-like modifier that is open, or 0. Nothing inside one is markup.
static int32_t open_literal(const Scanner* s)
{
    if (s->active_modifiers[MODIFIER_INDEX(VERBATIM_OPEN)])
        return '`';
    if (s->active_modifiers[MODIFIER_INDEX(INLINE_MATH_OPEN)])
        return '$';
    if (s->active_modifiers[MODIFIER_INDEX(INLINE_MACRO_OPEN)])
        return '&';
    return 0;
}

static bool parse_text(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    if (s->tag_context == TAG_IN_VERBATIM)
    {
        while (!is_newline(lexer->lookahead))
            advance(s);
        EMIT(s, WORD);
    }

    if (is_newline(lexer->lookahead))
        EMIT(s, WORD);

    if (is_blank(lexer->lookahead))
    {
        // Punctuation scanned before this blank is its own word, not part of the space or of " : ".
        if (s->consumed)
            EMIT(s, WORD);

        do
            advance(s);
        while (is_blank(lexer->lookahead));

        if (lexer->lookahead == ':')
        {
            advance(s);
            if (is_blank(lexer->lookahead))
            {
                advance(s);
                // " : " is content inside a verbatim that goes on to be closed.
                lexer->mark_end(lexer);
                if (open_literal(s) && finds_later(s, open_literal(s), 0))
                    EMIT(s, WORD);
                EMIT(s, INTERSECTING_MODIFIER);
            }
            EMIT(s, WORD);
        }

        EMIT(s, SPACE);
    }

    enum TokenType result = iswupper(lexer->lookahead) ? CAPITALIZED_WORD : WORD;

    do
    {
        bool is_special = false;
        switch (lexer->lookahead)
        {
        case ':':
        case '|':
        case '~':
        case '\\':
        case '<':
        case '>':
        case '[':
        case ']':
        case '{':
        case '}':
        case '(':
        case ')':
            is_special = true;
            break;
        default:
            break;
        }

        if (is_special || is_attached_modifier_char(lexer->lookahead))
            break;

        advance(s);
    } while (lexer->lookahead && !iswspace(lexer->lookahead) && lexer->lookahead != '\\');

    EMIT(s, result);
}

// A tag line holds a dot-separated name and then whitespace-separated parameters. Markup does not apply to either.
static bool scan_tag_line(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    if (is_blank(lexer->lookahead))
    {
        do
            advance(s);
        while (is_blank(lexer->lookahead));
        s->in_tag_parameters = true;
        EMIT(s, SPACE);
    }

    if (!s->in_tag_parameters && lexer->lookahead == '.')
    {
        advance(s);
        EMIT(s, TAG_DELIMITER);
    }

    enum TokenType result = iswupper(lexer->lookahead) ? CAPITALIZED_WORD : WORD;

    do
    {
        if (lexer->lookahead == '\\')
        {
            advance(s);
            if (is_newline(lexer->lookahead))
                break;
        }
        advance(s);
    } while (lexer->lookahead && !iswspace(lexer->lookahead) && (s->in_tag_parameters || lexer->lookahead != '.'));

    EMIT(s, result);
}

static void begin_tag_line(Scanner* s, enum TagType context)
{
    s->tag_context = context;
    s->in_tag_parameters = false;
}

static bool check_detached(Scanner* s,
                           const enum TokenType* results,
                           size_t count,
                           int32_t expected)
{
    TSLexer* lexer = s->lexer;
    size_t level = 0;
    s->parsed_chars = 0;

    do
    {
        if (lexer->lookahead != expected)
            break;

        advance(s);

        if (is_blank(lexer->lookahead))
        {
            size_t max_level = count - 1;
            enum TokenType token = results[level <= max_level ? level : max_level];

            while (is_blank(lexer->lookahead))
                advance(s);

            lexer->result_symbol = s->last_token = token;
            reset_active_modifiers(s);
            return true;
        }

        ++level;
        ++s->parsed_chars;
    } while (is_detached_modifier_char(lexer->lookahead));

    if (s->parsed_chars == 1)
    {
        enum TokenType mod;
        if (look_up_attached_mod(s->current, &mod) && !s->active_modifiers[MODIFIER_INDEX(mod)])
        {
            s->active_modifiers[MODIFIER_INDEX(mod)] = true;
            EMIT(s, mod);
        }
    }

    return false;
}

static bool check_detached_or_suffix(Scanner* s,
                                     const enum TokenType* results,
                                     size_t count,
                                     int32_t expected,
                                     size_t required_chars,
                                     enum TokenType suffix,
                                     bool advance_past_newline)
{
    TSLexer* lexer = s->lexer;

    if (check_detached(s, results, count, expected))
        return true;

    if (is_newline(lexer->lookahead) && s->parsed_chars >= required_chars)
    {
        if (advance_past_newline)
            advance(s);
        EMIT(s, suffix);
    }

    return false;
}

static bool scan_verbatim_tag(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    advance(s);
    lexer->mark_end(lexer);

    // A tag name follows its prefix immediately.
    if (!lexer->lookahead || iswspace(lexer->lookahead))
        EMIT(s, WORD);

    if (match_keyword(s, "end") && (iswspace(lexer->lookahead) || !lexer->lookahead))
    {
        while (is_blank(lexer->lookahead))
            advance(s);

        if ((iswspace(lexer->lookahead) || !lexer->lookahead) && s->tag_context == TAG_IN_VERBATIM)
        {
            s->tag_context = TAG_NONE;
            EMIT(s, RANGED_VERBATIM_TAG_END);
        }

        EMIT(s, WORD);
    }

    if (s->last_token == RANGED_VERBATIM_TAG || s->tag_context == TAG_IN_VERBATIM)
        EMIT(s, WORD);

    begin_tag_line(s, TAG_ON_VERBATIM);
    EMIT(s, RANGED_VERBATIM_TAG);
}

static bool scan_macro_tag(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    advance(s);
    lexer->mark_end(lexer);

    // A tag name follows its prefix immediately.
    if (!lexer->lookahead || iswspace(lexer->lookahead))
        EMIT(s, WORD);

    if (match_keyword(s, "end") && (iswspace(lexer->lookahead) || !lexer->lookahead))
    {
        while (lexer->lookahead && iswspace(lexer->lookahead) && !is_newline(lexer->lookahead))
            advance(s);

        if ((iswspace(lexer->lookahead) || !lexer->lookahead) && s->tag_level)
        {
            --s->tag_level;
            EMIT(s, MACRO_TAG_END);
        }

        EMIT(s, WORD);
    }

    if (lexer->lookahead == '=')
    {
        advance(s);
        if (lexer->lookahead == '=')
        {
            do
                advance(s);
            while (lexer->lookahead == '=');

            lexer->mark_end(lexer);
            advance(s);
            EMIT(s, is_newline(s->current) ? STRONG_PARAGRAPH_DELIMITER : WORD);
        }
        lexer->mark_end(lexer);
        EMIT(s, WORD);
    }

    if (s->last_token == MACRO_TAG)
        EMIT(s, WORD);

    begin_tag_line(s, TAG_ON_REGULAR);
    ++s->tag_level;
    EMIT(s, MACRO_TAG);
}

static bool scan_ranged_tag(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    advance(s);
    lexer->mark_end(lexer);

    // A tag name follows its prefix immediately.
    if (!lexer->lookahead || iswspace(lexer->lookahead))
        EMIT(s, WORD);

    if (match_keyword(s, "end") && (iswspace(lexer->lookahead) || !lexer->lookahead))
    {
        while (is_blank(lexer->lookahead))
            advance(s);

        if ((iswspace(lexer->lookahead) || !lexer->lookahead) && s->tag_level)
        {
            --s->tag_level;
            EMIT(s, RANGED_TAG_END);
        }

        EMIT(s, WORD);
    }

    if (s->last_token == RANGED_TAG)
        EMIT(s, WORD);

    begin_tag_line(s, TAG_ON_REGULAR);
    ++s->tag_level;
    EMIT(s, RANGED_TAG);
}

// Brackets nested deeper than this are text. Giving up there bounds the total cost of many unclosed brackets.
#define MAX_BRACKET_DEPTH 4

// Whether the paragraph goes on to close the bracket just scanned. Without a closer the bracket is text, not a link.
// The token ends after the opening bracket either way.
static bool has_closer(Scanner* s, int32_t opener, int32_t closer)
{
    unsigned depth = 0;
    TSLexer* lexer = s->lexer;
    const Scanner start = *s;
    bool found = false;
    bool blank_line = false;

    lexer->mark_end(lexer);
    s->current = 0;

    for (unsigned i = 0; i < CLOSER_SEARCH_LIMIT && lexer->lookahead; ++i)
    {
        if (lexer->lookahead == closer && i > 0 && !iswspace(s->current))
        {
            if (depth == 0)
            {
                found = true;
                break;
            }
            --depth;
        }
        else if (lexer->lookahead == opener && ++depth >= MAX_BRACKET_DEPTH)
            break;
        if (lexer->lookahead == '\\')
            advance(s);
        else if (lexer->lookahead == '\n' || lexer->lookahead == '\r')
        {
            if (blank_line)
                break;
            blank_line = true;
        }
        else if (!iswspace(lexer->lookahead))
            blank_line = false;
        advance(s);
    }

    *s = start;
    return found;
}

// Whether the text after "(" is a detached modifier extension, not a parenthesis that starts the item's text.
static bool starts_extension(Scanner* s)
{
    TSLexer* lexer = s->lexer;
    const Scanner start = *s;
    bool result = false;

    lexer->mark_end(lexer);
    switch (lexer->lookahead)
    {
    case '#':
    case '@':
    case '<':
    case '>':
    case '+':
        result = true;
        break;
    case ' ':
    case '\t':
    case '-':
    case 'x':
    case '=':
    case '_':
    case '!':
    case '?':
        advance(s);
        while (is_blank(lexer->lookahead))
            advance(s);
        result = lexer->lookahead == ')' || lexer->lookahead == '|';
        break;
    default:
        break;
    }

    *s = start;
    return result;
}

static bool check_detached_mod_extension(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    switch (s->last_token)
    {
    case DETACHED_MODIFIER_EXTENSION_BEGIN:
    case MODIFIER_EXTENSION_DELIMITER:
    {
        enum TokenType tok;
        switch (lexer->lookahead)
        {
        case '#':
            tok = PRIORITY;
            break;
        case '@':
            tok = TIMESTAMP;
            break;
        case ' ':
        case '\t':
        case '\v':
            tok = TODO_ITEM_UNDONE;
            break;
        case '-':
            tok = TODO_ITEM_PENDING;
            break;
        case 'x':
            tok = TODO_ITEM_DONE;
            break;
        case '=':
            tok = TODO_ITEM_ON_HOLD;
            break;
        case '_':
            tok = TODO_ITEM_CANCELLED;
            break;
        case '!':
            tok = TODO_ITEM_URGENT;
            break;
        case '?':
            tok = TODO_ITEM_UNCERTAIN;
            break;
        case '+':
            tok = TODO_ITEM_RECURRING;
            break;
        case '<':
            tok = DUE_DATE;
            break;
        case '>':
            tok = START_DATE;
            break;
        default:
            advance(s);
            return false;
        }

        advance(s);
        while (iswspace(lexer->lookahead))
            advance(s);
        EMIT(s, tok);
    }

    case TIMESTAMP:
    case PRIORITY:
    case TODO_ITEM_RECURRING:
    case DUE_DATE:
    case START_DATE:
        if (lexer->lookahead == ')')
        {
            advance(s);
            EMIT(s, DETACHED_MODIFIER_EXTENSION_END);
        }
        if (lexer->lookahead == '|')
        {
            advance(s);
            EMIT(s, MODIFIER_EXTENSION_DELIMITER);
        }

        while (lexer->lookahead && lexer->lookahead != '|' && lexer->lookahead != ')')
            advance(s);

        EMIT(s, s->last_token == PRIORITY ? PRIORITY_DATA : TIMESTAMP_DATA);

    case TODO_ITEM_UNDONE:
    case TODO_ITEM_PENDING:
    case TODO_ITEM_DONE:
    case TODO_ITEM_ON_HOLD:
    case TODO_ITEM_CANCELLED:
    case TODO_ITEM_URGENT:
    case TODO_ITEM_UNCERTAIN:
    case TIMESTAMP_DATA:
    case PRIORITY_DATA:
        if (lexer->lookahead == ')')
        {
            advance(s);
            EMIT(s, DETACHED_MODIFIER_EXTENSION_END);
        }
        if (lexer->lookahead == '|')
        {
            advance(s);
            EMIT(s, MODIFIER_EXTENSION_DELIMITER);
        }
        return false;

    default:
        if (s->last_token < HEADING1 || s->last_token > MULTI_TABLE_CELL_SUFFIX)
            return false;
        if (lexer->lookahead == '(')
        {
            advance(s);
            EMIT(s, starts_extension(s) ? DETACHED_MODIFIER_EXTENSION_BEGIN : WORD);
        }
        if (lexer->lookahead == ')')
        {
            advance(s);
            EMIT(s, DETACHED_MODIFIER_EXTENSION_END);
        }
        return false;
    }
}

static bool check_link_location(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    switch (s->last_token)
    {
    case LINK_LOCATION_BEGIN:
        if (lexer->lookahead == ':')
        {
            lexer->result_symbol = s->last_token = LINK_FILE_BEGIN;
            advance(s);
            return !iswspace(lexer->lookahead);
        }
        /* fall through */

    case INTERSECTING_MODIFIER:
    case LINK_FILE_END:
    {
        enum TokenType target;
        switch (lexer->lookahead)
        {
        case '?':
            target = LINK_TARGET_WIKI;
            break;
        case '#':
            target = LINK_TARGET_GENERIC;
            break;
        case '/':
            if (s->last_token == LINK_FILE_END)
                return false;
            target = LINK_TARGET_EXTERNAL_FILE;
            break;
        case '@':
            if (s->last_token == LINK_FILE_END)
                return false;
            target = LINK_TARGET_TIMESTAMP;
            break;
        case '$':
            target = LINK_TARGET_DEFINITION;
            break;
        case '^':
            target = LINK_TARGET_FOOTNOTE;
            break;
        case '*':
        {
            advance(s);
            size_t extra = 0;
            while (lexer->lookahead == '*')
            {
                ++extra;
                advance(s);
            }

            lexer->result_symbol = s->last_token =
                (enum TokenType)(LINK_TARGET_HEADING1 + (extra <= 5 ? extra : 5));

            if (!iswspace(lexer->lookahead))
                return false;
            while (iswspace(lexer->lookahead))
                advance(s);
            return true;
        }
        default:
            EMIT(s, iswdigit(lexer->lookahead) ? LINK_TARGET_LINE_NUMBER : LINK_TARGET_URL);
        }

        advance(s);
        if (!iswspace(lexer->lookahead))
            return false;
        while (iswspace(lexer->lookahead))
            advance(s);
        EMIT(s, target);
    }

    case LINK_FILE_BEGIN:
        while (lexer->lookahead)
        {
            if (lexer->lookahead == ':' && s->current != '\\')
                break;
            if (lexer->lookahead == '`' || lexer->lookahead == '%' || lexer->lookahead == '&')
                return false;
            if (lexer->lookahead == '$' && s->current != ':')
                return false;
            advance(s);
        }
        EMIT(s, LINK_FILE_TEXT);

    case LINK_FILE_TEXT:
        if (lexer->lookahead == ':')
        {
            lexer->result_symbol = s->last_token = LINK_FILE_END;
            advance(s);
            switch (lexer->lookahead)
            {
            case '}':
            case '#':
            case '%':
            case '$':
            case '^':
            case '*':
                return true;
            default:
                return iswdigit(lexer->lookahead);
            }
        }
        /* fall through */

    default:
        return false;
    }
}

// Each modifier opens and closes at most once, so a longer unbroken run of modifier characters cannot all be markup.
#define MAX_MODIFIER_RUN (2 * MODIFIER_COUNT)

static bool check_attached(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    if (lexer->lookahead == ':')
    {
        bool prev_is_ws = !s->current || iswspace(s->current);
        advance(s);
        if (prev_is_ws || iswspace(lexer->lookahead))
            return false;
        EMIT(s, LINK_MODIFIER);
    }

    if (lexer->lookahead == '|')
    {
        advance(s);

        enum TokenType next_mod;
        bool next_is_mod = look_up_attached_mod(lexer->lookahead, &next_mod);

        if (s->last_token >= BOLD_OPEN && s->last_token <= INLINE_MACRO_CLOSE &&
            (s->last_token % 2) == (BOLD_OPEN % 2))
        {
            if (s->last_token != VERBATIM_OPEN && s->last_token != INLINE_MACRO_OPEN &&
                s->last_token != INLINE_MATH_OPEN && !can_open_modifier(s))
                return false;
            // `|` between a literal's two characters, as in a verbatim pipe, opens the free form only when the
            // free form is closed; otherwise it is the content.
            int32_t literal = s->last_token == VERBATIM_OPEN ? '`' :
                              s->last_token == INLINE_MATH_OPEN ? '$' :
                              s->last_token == INLINE_MACRO_OPEN ? '&' : 0;
            if (literal && lexer->lookahead == literal)
            {
                lexer->mark_end(lexer);
                if (!finds_later(s, '|', literal))
                    EMIT(s, WORD);
            }
            EMIT(s, FREE_FORM_MODIFIER_OPEN);
        }

        if (next_is_mod)
        {
            if (!can_open_modifier(s) &&
                !(next_mod == VERBATIM_OPEN &&
                  s->active_modifiers[MODIFIER_INDEX(VERBATIM_OPEN)]) &&
                !(next_mod == INLINE_MATH_OPEN &&
                  s->active_modifiers[MODIFIER_INDEX(INLINE_MATH_OPEN)]) &&
                !(next_mod == INLINE_MACRO_OPEN &&
                  s->active_modifiers[MODIFIER_INDEX(INLINE_MACRO_OPEN)]))
                return false;
            EMIT(s, FREE_FORM_MODIFIER_CLOSE);
        }

        EMIT(s, WORD);
    }

    enum TokenType mod;
    if (!look_up_attached_mod(lexer->lookahead, &mod))
        return false;

    int32_t mod_char = lexer->lookahead;

    // A link modifier between two modifiers does not break the run.
    s->modifier_run = is_attached_modifier_char(s->current) || s->current == ':' ? s->modifier_run + 1 : 0;
    if (s->modifier_run >= MAX_MODIFIER_RUN)
    {
        // The parser keeps every reading of each modifier alive, which is cubic over a long run.
        do
            advance(s);
        while (is_attached_modifier_char(lexer->lookahead) || lexer->lookahead == ':');
        EMIT(s, WORD);
    }

    if (iswspace(s->current) ||
        (iswpunct(s->current) && s->last_token != FREE_FORM_MODIFIER_CLOSE) || !s->current)
    {
        advance(s);

        if (lexer->lookahead == mod_char)
        {
            while (lexer->lookahead == mod_char)
                advance(s);
            return false;
        }

        if (!iswspace(lexer->lookahead) && !s->active_modifiers[MODIFIER_INDEX(mod)] &&
            can_open_modifier(s))
        {
            s->active_modifiers[MODIFIER_INDEX(mod)] = true;
            ++s->openers;
            EMIT(s, mod);
        }
    }
    else
    {
        advance(s);
    }

    if (lexer->lookahead == mod_char)
    {
        while (lexer->lookahead == mod_char)
            advance(s);
        return false;
    }

    enum TokenType close_tok = (enum TokenType)(mod + 1);

    enum TokenType next_mod;
    if (look_up_attached_mod(lexer->lookahead, &next_mod))
    {
        s->active_modifiers[MODIFIER_INDEX(mod)] = false;
        EMIT(s, close_tok);
    }

    if ((!iswspace(s->previous) || !s->previous) &&
        (iswspace(lexer->lookahead) || iswpunct(lexer->lookahead) || !lexer->lookahead))
    {
        s->active_modifiers[MODIFIER_INDEX(mod)] = false;
        EMIT(s, close_tok);
    }

    return false;
}

static bool scan_punctuation(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    switch (lexer->lookahead)
    {
    case '<':
        advance(s);
        if (!iswspace(lexer->lookahead))
        {
            if (!has_closer(s, '<', '>'))
                EMIT(s, WORD);
            s->in_link_location = true;
            EMIT(s, INLINE_LINK_TARGET_OPEN);
        }
        break;

    case '>':
        advance(s);
        if (!iswspace(s->previous) && s->last_token != LINK_LOCATION_BEGIN &&
            s->last_token != LINK_FILE_END)
        {
            s->in_link_location = false;
            EMIT(s, INLINE_LINK_TARGET_CLOSE);
        }
        break;

    case '(':
        advance(s);
        if (!iswspace(lexer->lookahead) && lexer->lookahead != ')' && s->last_token != NONE &&
            ((s->last_token >= BOLD_OPEN && s->last_token <= INLINE_MACRO_CLOSE &&
              (s->last_token % 2) == (BOLD_CLOSE % 2)) ||
             s->last_token == LINK_DESCRIPTION_END || s->last_token == LINK_LOCATION_END ||
             s->last_token == INLINE_LINK_TARGET_CLOSE))
        {
            EMIT(s, has_closer(s, '(', ')') ? ATTACHED_MODIFIER_BEGIN : WORD);
        }
        EMIT(s, WORD);

    case ')':
        advance(s);
        if (!iswspace(s->previous))
            EMIT(s, ATTACHED_MODIFIER_END);
        break;

    case '[':
        advance(s);
        if (!iswspace(lexer->lookahead))
            EMIT(s, has_closer(s, '[', ']') ? LINK_DESCRIPTION_BEGIN : WORD);
        break;

    case ']':
        advance(s);
        if (!iswspace(s->previous))
            EMIT(s, LINK_DESCRIPTION_END);
        break;

    case '{':
        advance(s);
        // Only the last of consecutive braces can open a link. An error per brace is quadratic to recover from.
        if (lexer->lookahead == '{')
            EMIT(s, WORD);
        if (!iswspace(lexer->lookahead))
        {
            if (!has_closer(s, '{', '}'))
                EMIT(s, WORD);
            s->in_link_location = true;
            EMIT(s, LINK_LOCATION_BEGIN);
        }
        break;

    case '}':
        advance(s);
        if (!iswspace(s->previous))
        {
            s->in_link_location = false;
            EMIT(s, LINK_LOCATION_END);
        }
        break;
    }

    return false;
}

static bool scan_newline(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    advance(s);
    lexer->result_symbol = s->last_token = LINE_BREAK;

    if (lexer->eof(lexer) || !lexer->lookahead)
    {
        reset_active_modifiers(s);
        return true;
    }

    if (IS_TAG_ON_LINE(s->tag_context))
    {
        s->tag_context = (enum TagType)((char)s->tag_context + 1);
        return true;
    }

    if (is_newline(lexer->lookahead))
    {
        advance(s);
        lexer->result_symbol = s->last_token = PARAGRAPH_BREAK;
        s->block = NO_BLOCK;
        reset_active_modifiers(s);
    }

    return true;
}

// The kind of block a line starting with `c` belongs to, where `is_modifier` says that a blank follows the run.
static enum Block block_of(int32_t c, bool is_modifier)
{
    if (!is_modifier)
        return PARAGRAPH;

    switch (c)
    {
    case '-':
    case '~':
        return LIST;
    case '>':
        return QUOTE;
    default:
        return NO_BLOCK;
    }
}

// Whether no element follows that a carryover tag could apply to: only further carryover tags before the end of the
// document, a delimiting line, the end of a range or an infirm tag. A weak carryover applies to the very next
// element, so a blank line also leaves it dangling.
static bool is_dangling_carryover(Scanner* s, bool is_weak)
{
    TSLexer* lexer = s->lexer;
    const Scanner start = *s;
    bool result = false;
    unsigned scanned = 0;

    lexer->mark_end(lexer);
    while (scanned < CLOSER_SEARCH_LIMIT)
    {
        // Skip the rest of the current line and any blank lines.
        while (lexer->lookahead && !is_newline(lexer->lookahead) && scanned++ < CLOSER_SEARCH_LIMIT)
            advance(s);
        unsigned newlines = 0;
        while (lexer->lookahead && iswspace(lexer->lookahead) && scanned++ < CLOSER_SEARCH_LIMIT)
        {
            newlines += lexer->lookahead == '\n' || lexer->lookahead == '\r';
            advance(s);
        }

        int32_t first = lexer->lookahead;
        if (!first || (is_weak && newlines > 1))
        {
            result = true;
            break;
        }

        advance(s);
        int32_t second = lexer->lookahead;

        if ((first == '#' || first == '+') && second && second != first && !iswspace(second))
        {
            continue;
        }

        unsigned count = 1;
        while (lexer->lookahead == first)
        {
            advance(s);
            ++count;
        }

        bool is_range_tag = first == '|' || first == '=' || first == '@';
        // A heading takes no carryover from the content of a heading it closes.
        if (first == '*' && count <= s->heading_level && is_blank(lexer->lookahead))
            result = true;
        else if (first == '.')
            result = count == 1;
        else if (is_range_tag && count == 1 && lexer->lookahead == 'e' && match_keyword(s, "end"))
            result = !lexer->lookahead || iswspace(lexer->lookahead);
        else if (first == '=' && count > 1)
            result = is_newline(lexer->lookahead);
        else
        {
            bool is_delimiter = is_newline(lexer->lookahead) &&
                                (((first == '-' || first == '_') && count > 2) ||
                                 ((first == '$' || first == '^' || first == ':') && count == 2));
            bool is_other_block =
                is_weak && s->block != NO_BLOCK &&
                (is_range_tag || block_of(first, is_detached_modifier_char(first) && is_blank(lexer->lookahead)) !=
                                     (enum Block)s->block);
            result = is_delimiter || is_other_block;
        }
        break;
    }

    *s = start;
    return result;
}

static bool scan_line_start(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    while (is_blank(lexer->lookahead))
        skip(s);

    if (lexer->lookahead == '@')
        return scan_verbatim_tag(s);

    if (s->tag_context == TAG_IN_VERBATIM)
        return parse_text(s);

    if (lexer->lookahead == '=')
        return scan_macro_tag(s);

    if (lexer->lookahead == '|')
        return scan_ranged_tag(s);

    if (lexer->lookahead == '#')
    {
        advance(s);
        if (!lexer->lookahead || iswspace(lexer->lookahead))
            EMIT(s, is_newline(lexer->lookahead) ? INDENT_SEGMENT : WORD);
        begin_tag_line(s, TAG_ON_REGULAR);
        EMIT(s, is_dangling_carryover(s, false) ? DANGLING_STRONG_CARRYOVER : STRONG_CARRYOVER);
    }

    if (lexer->lookahead == '+')
    {
        advance(s);
        if (!lexer->lookahead || iswspace(lexer->lookahead))
            EMIT(s, WORD);
        if (lexer->lookahead != '+')
        {
            begin_tag_line(s, TAG_ON_REGULAR);
            EMIT(s, is_dangling_carryover(s, true) ? DANGLING_WEAK_CARRYOVER : WEAK_CARRYOVER);
        }
    }

    if (lexer->lookahead == '.')
    {
        advance(s);
        if (!lexer->lookahead || iswspace(lexer->lookahead))
            EMIT(s, WORD);
        if (lexer->lookahead != '.')
        {
            begin_tag_line(s, TAG_ON_REGULAR);
            EMIT(s, INFIRM_TAG);
        }
    }

    {
        const enum TokenType toks[] = {HEADING1, HEADING2, HEADING3, HEADING4, HEADING5, HEADING6};
        if (check_detached(s, toks, 6, '*'))
            return true;
    }

    {
        const enum TokenType toks[] = {QUOTE1, QUOTE2, QUOTE3, QUOTE4, QUOTE5, QUOTE6};
        if (check_detached(s, toks, 6, '>'))
            return true;
    }

    {
        const enum TokenType toks[] = {UNORDERED_LIST1, UNORDERED_LIST2, UNORDERED_LIST3,
                                       UNORDERED_LIST4, UNORDERED_LIST5, UNORDERED_LIST6};
        if (check_detached_or_suffix(s, toks, 6, '-', 3, WEAK_PARAGRAPH_DELIMITER, true))
            return true;
    }

    {
        const enum TokenType toks[] = {ORDERED_LIST1, ORDERED_LIST2, ORDERED_LIST3,
                                       ORDERED_LIST4, ORDERED_LIST5, ORDERED_LIST6};
        if (check_detached(s, toks, 6, '~'))
            return true;
        if (is_newline(lexer->lookahead) && s->parsed_chars == 1)
        {
            if (lexer->eof(lexer))
            {
                reset_active_modifiers(s);
                return false;
            }
            EMIT(s, TRAILING_MODIFIER);
        }
    }

    {
        const enum TokenType toks[] = {SINGLE_DEFINITION, MULTI_DEFINITION, NONE};
        if (check_detached_or_suffix(s, toks, 3, '$', 2, MULTI_DEFINITION_SUFFIX, true))
            return true;
    }

    {
        const enum TokenType toks[] = {SINGLE_FOOTNOTE, MULTI_FOOTNOTE, NONE};
        if (check_detached_or_suffix(s, toks, 3, '^', 2, MULTI_FOOTNOTE_SUFFIX, true))
            return true;
    }

    {
        const enum TokenType toks[] = {SINGLE_TABLE_CELL, MULTI_TABLE_CELL, NONE};
        if (check_detached_or_suffix(s, toks, 3, ':', 2, MULTI_TABLE_CELL_SUFFIX, true))
            return true;
    }

    {
        const enum TokenType toks[] = {NONE, NONE};
        if (check_detached_or_suffix(s, toks, 2, '_', 3, HORIZONTAL_LINE, false))
            return true;
    }

    return false;
}

static bool scan_slide_or_indent(Scanner* s)
{
    TSLexer* lexer = s->lexer;

    if (!((s->last_token >= HEADING1 && s->last_token <= MULTI_TABLE_CELL_SUFFIX) ||
          s->last_token == DETACHED_MODIFIER_EXTENSION_END))
        return false;

    if (lexer->lookahead != ':')
        return false;

    advance(s);
    bool is_indent = false;

    if (lexer->lookahead == ':')
    {
        advance(s);
        is_indent = true;
    }

    if (!is_newline(lexer->lookahead))
        EMIT(s, WORD);

    advance(s);
    EMIT(s, (enum TokenType)(SLIDE + is_indent));
}

static bool scanner_scan(Scanner* s, const bool* valid_symbols)
{
    TSLexer* lexer = s->lexer;
    lexer->result_symbol = NONE;

    if (lexer->eof(lexer) || !lexer->lookahead)
    {
        reset_active_modifiers(s);
        // A tag on the last line needs no newline.
        if (IS_TAG_ON_LINE(s->tag_context))
        {
            s->tag_context = (enum TagType)(s->tag_context + 1);
            EMIT(s, LINE_BREAK);
        }
        return false;
    }

    if (s->last_token == TRAILING_MODIFIER)
    {
        advance(s);
        s->consumed = false;
        return parse_text(s);
    }

    if (is_newline(lexer->lookahead))
        return scan_newline(s);

    if (IS_TAG_ON_LINE(s->tag_context))
        return scan_tag_line(s);

    if (is_at_line_start(s))
    {
        bool emitted = scan_line_start(s);
        enum TokenType token = emitted ? (enum TokenType)lexer->result_symbol : NONE;

        if (token >= QUOTE1 && token <= QUOTE6)
            s->block = QUOTE;
        else if (token >= UNORDERED_LIST1 && token <= ORDERED_LIST6)
            s->block = LIST;
        else if (token >= HEADING1 && token <= HEADING6)
        {
            s->block = NO_BLOCK;
            s->heading_level = (uint8_t)(token - HEADING1 + 1);
        }
        else if (token == STRONG_PARAGRAPH_DELIMITER)
        {
            s->block = NO_BLOCK;
            s->heading_level = 0;
        }
        else if (token == HORIZONTAL_LINE || (token >= MACRO_TAG && token <= INFIRM_TAG))
            s->block = NO_BLOCK;
        else if (token == WEAK_PARAGRAPH_DELIMITER)
        {
            s->block = CLOSED;
            if (s->heading_level)
                --s->heading_level;
        }
        else if (token == MULTI_DEFINITION_SUFFIX || token == MULTI_FOOTNOTE_SUFFIX || token == MULTI_TABLE_CELL_SUFFIX)
            s->block = CLOSED;
        // A carryover belongs to what follows it.
        else if (!(token >= WEAK_CARRYOVER && token <= STRONG_CARRYOVER) &&
                 !(token >= DANGLING_STRONG_CARRYOVER && token <= DANGLING_WEAK_CARRYOVER))
            s->block = PARAGRAPH;
        if (emitted)
            return true;
    }

    if (lexer->lookahead == '~')
    {
        advance(s);
        lexer->mark_end(lexer);
        if (is_newline(lexer->lookahead))
        {
            advance(s);
            if (lexer->eof(lexer))
            {
                reset_active_modifiers(s);
                return false;
            }
            EMIT(s, TRAILING_MODIFIER);
        }
        s->consumed = false;
        return parse_text(s);
    }

    if (lexer->lookahead == '\\')
    {
        advance(s);
        // The grammar lexes the escaped character, so an escaped newline is recorded here.
        s->at_escaped_newline = lexer->lookahead == '\n';
        EMIT(s, ESCAPE_SEQUENCE);
    }

    // An attribute is free text, such as (lang:org).
    if (s->last_token == ATTACHED_MODIFIER_BEGIN && !is_attribute_end(lexer->lookahead))
    {
        do
            advance(s);
        while (!is_attribute_end(lexer->lookahead));
        EMIT(s, WORD);
    }

    if (check_detached_mod_extension(s))
        return true;

    if (scan_slide_or_indent(s))
        return true;

    if (scan_punctuation(s))
        return true;

    if (s->in_link_location && check_link_location(s))
        return true;

    if (check_attached(s))
        return true;

    return parse_text(s);
}

void* tree_sitter_norg_external_scanner_create(void)
{
    Scanner* s = (Scanner*)ts_calloc(1, sizeof(Scanner));
    s->tag_context = TAG_NONE;
    return s;
}

void tree_sitter_norg_external_scanner_destroy(void* payload)
{
    ts_free(payload);
}

bool tree_sitter_norg_external_scanner_scan(void* payload,
                                            TSLexer* lexer,
                                            const bool* valid_symbols)
{
    Scanner* s = (Scanner*)payload;
    s->lexer = lexer;
    s->consumed = false;
    return scanner_scan(s, valid_symbols);
}

// last_token, tag_level (2 bytes), tag_context, in_link_location, modifier_run, at_escaped_newline, in_tag_parameters,
// block, heading_level, current, previous, modifiers
#define STATE_SIZE (10 + 2 * sizeof(int32_t) + MODIFIER_COUNT + sizeof(uint16_t))
_Static_assert(STATE_SIZE <= TREE_SITTER_SERIALIZATION_BUFFER_SIZE, "scanner state too large");

unsigned tree_sitter_norg_external_scanner_serialize(void* payload, char* buffer)
{
    Scanner* s = (Scanner*)payload;
    size_t level = s->tag_level < UINT16_MAX ? s->tag_level : UINT16_MAX;

    buffer[0] = (char)s->last_token;
    buffer[1] = (char)(level & 0xff);
    buffer[2] = (char)(level >> 8);
    buffer[3] = (char)s->tag_context;
    buffer[4] = (char)s->in_link_location;
    buffer[5] = (char)s->modifier_run;
    buffer[6] = (char)s->at_escaped_newline;
    buffer[7] = (char)s->in_tag_parameters;
    buffer[8] = (char)s->block;
    buffer[9] = (char)s->heading_level;
    memcpy(buffer + 10, &s->current, sizeof(int32_t));
    memcpy(buffer + 10 + sizeof(int32_t), &s->previous, sizeof(int32_t));
    memcpy(buffer + 10 + 2 * sizeof(int32_t) + MODIFIER_COUNT, &s->openers, sizeof(uint16_t));

    for (int i = 0; i < MODIFIER_COUNT; ++i)
        buffer[10 + 2 * sizeof(int32_t) + i] = s->active_modifiers[i];

    return STATE_SIZE;
}

void tree_sitter_norg_external_scanner_deserialize(void* payload,
                                                   const char* buffer,
                                                   unsigned length)
{
    Scanner* s = (Scanner*)payload;

    s->last_token = NONE;
    s->tag_level = 0;
    s->tag_context = TAG_NONE;
    s->in_link_location = false;
    s->current = 0;
    s->previous = 0;
    s->at_escaped_newline = false;
    s->in_tag_parameters = false;
    s->block = NO_BLOCK;
    s->heading_level = 0;
    s->parsed_chars = 0;
    s->modifier_run = 0;
    reset_active_modifiers(s);

    if (length != STATE_SIZE)
        return;

    s->last_token = (enum TokenType)(unsigned char)buffer[0];
    s->tag_level = (size_t)(unsigned char)buffer[1] | ((size_t)(unsigned char)buffer[2] << 8);
    s->tag_context = (enum TagType)buffer[3];
    s->in_link_location = (bool)buffer[4];
    s->modifier_run = (uint8_t)buffer[5];
    s->at_escaped_newline = (bool)buffer[6];
    s->in_tag_parameters = (bool)buffer[7];
    s->block = (uint8_t)buffer[8];
    s->heading_level = (uint8_t)buffer[9];
    memcpy(&s->current, buffer + 10, sizeof(int32_t));
    memcpy(&s->previous, buffer + 10 + sizeof(int32_t), sizeof(int32_t));
    memcpy(&s->openers, buffer + 10 + 2 * sizeof(int32_t) + MODIFIER_COUNT, sizeof(uint16_t));

    for (int i = 0; i < MODIFIER_COUNT; ++i)
        s->active_modifiers[i] = buffer[10 + 2 * sizeof(int32_t) + i];
}
