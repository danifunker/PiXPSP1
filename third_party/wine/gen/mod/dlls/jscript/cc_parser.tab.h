/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison interface for Yacc-like parsers in C

   Copyright (C) 1984, 1989-1990, 2000-2015, 2018-2021 Free Software Foundation,
   Inc.

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program.  If not, see <https://www.gnu.org/licenses/>.  */

/* As a special exception, you may create a larger work that contains
   part or all of the Bison parser skeleton and distribute that work
   under terms of your choice, so long as that work isn't itself a
   parser generator using the skeleton or a modified version thereof
   as a parser skeleton.  Alternatively, if you modify or redistribute
   the parser skeleton itself, you may (at your option) remove this
   special exception, which will cause the skeleton and the resulting
   Bison output files to be licensed under the GNU General Public
   License without this special exception.

   This special exception was added by the Free Software Foundation in
   version 2.2 of Bison.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

#ifndef YY_CC_PARSER_RUN_MEDIA_DANI_BIGDISK_SRC_WINE_GEN_MOD_DLLS_JSCRIPT_CC_PARSER_TAB_H_INCLUDED
# define YY_CC_PARSER_RUN_MEDIA_DANI_BIGDISK_SRC_WINE_GEN_MOD_DLLS_JSCRIPT_CC_PARSER_TAB_H_INCLUDED
/* Debug traces.  */
#ifndef CC_PARSER_DEBUG
# if defined YYDEBUG
#if YYDEBUG
#   define CC_PARSER_DEBUG 1
#  else
#   define CC_PARSER_DEBUG 0
#  endif
# else /* ! defined YYDEBUG */
#  define CC_PARSER_DEBUG 0
# endif /* ! defined YYDEBUG */
#endif  /* ! defined CC_PARSER_DEBUG */
#if CC_PARSER_DEBUG
extern int cc_parser_debug;
#endif

/* Token kinds.  */
#ifndef CC_PARSER_TOKENTYPE
# define CC_PARSER_TOKENTYPE
  enum cc_parser_tokentype
  {
    CC_PARSER_EMPTY = -2,
    CC_PARSER_EOF = 0,             /* "end of file"  */
    CC_PARSER_error = 256,         /* error  */
    CC_PARSER_UNDEF = 257,         /* "invalid token"  */
    tEQ = 258,                     /* tEQ  */
    tEQEQ = 259,                   /* tEQEQ  */
    tNEQ = 260,                    /* tNEQ  */
    tNEQEQ = 261,                  /* tNEQEQ  */
    tLSHIFT = 262,                 /* tLSHIFT  */
    tRSHIFT = 263,                 /* tRSHIFT  */
    tRRSHIFT = 264,                /* tRRSHIFT  */
    tOR = 265,                     /* tOR  */
    tAND = 266,                    /* tAND  */
    tLEQ = 267,                    /* tLEQ  */
    tGEQ = 268,                    /* tGEQ  */
    tCCValue = 269                 /* tCCValue  */
  };
  typedef enum cc_parser_tokentype cc_parser_token_kind_t;
#endif

/* Value type.  */
#if ! defined CC_PARSER_STYPE && ! defined CC_PARSER_STYPE_IS_DECLARED
union CC_PARSER_STYPE
{
#line 37 "/run/media/dani/BigDisk/src/wine/dlls/jscript/cc_parser.y"

    ccval_t ccval;

#line 90 "/run/media/dani/BigDisk/src/wine-gen/mod/dlls/jscript/cc_parser.tab.h"

};
typedef union CC_PARSER_STYPE CC_PARSER_STYPE;
# define CC_PARSER_STYPE_IS_TRIVIAL 1
# define CC_PARSER_STYPE_IS_DECLARED 1
#endif




int cc_parser_parse (parser_ctx_t *ctx);


#endif /* !YY_CC_PARSER_RUN_MEDIA_DANI_BIGDISK_SRC_WINE_GEN_MOD_DLLS_JSCRIPT_CC_PARSER_TAB_H_INCLUDED  */
