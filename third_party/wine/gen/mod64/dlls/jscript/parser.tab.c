/* A Bison parser, made by GNU Bison 3.8.2.  */

/* Bison implementation for Yacc-like parsers in C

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

/* C LALR(1) parser skeleton written by Richard Stallman, by
   simplifying the original so-called "semantic" parser.  */

/* DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
   especially those whose name start with YY_ or yy_.  They are
   private implementation details that can be changed or removed.  */

/* All symbols defined below should begin with yy or YY, to avoid
   infringing on user name space.  This should be done even for local
   variables, as they might otherwise be expanded by user macros.
   There are some unavoidable exceptions within include files to
   define necessary library symbols; they are noted "INFRINGES ON
   USER NAME SPACE" below.  */

/* Identify Bison output, and Bison version.  */
#define YYBISON 30802

/* Bison version string.  */
#define YYBISON_VERSION "3.8.2"

/* Skeleton name.  */
#define YYSKELETON_NAME "yacc.c"

/* Pure parsers.  */
#define YYPURE 1

/* Push parsers.  */
#define YYPUSH 0

/* Pull parsers.  */
#define YYPULL 1

/* Substitute the type names.  */
#define YYSTYPE         PARSER_STYPE
#define YYLTYPE         PARSER_LTYPE
/* Substitute the variable and function names.  */
#define yyparse         parser_parse
#define yylex           parser_lex
#define yyerror         parser_error
#define yydebug         parser_debug
#define yynerrs         parser_nerrs

/* First part of user prologue.  */
#line 19 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"


#include "jscript.h"
#include "engine.h"
#include "parser.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(jscript);

static int parser_error(unsigned*,parser_ctx_t*,const char*);
static void set_error(parser_ctx_t*,unsigned,HRESULT);
static BOOL explicit_error(parser_ctx_t*,void*,WCHAR);
static BOOL allow_auto_semicolon(parser_ctx_t*);

static literal_t *new_string_literal(parser_ctx_t*,jsstr_t*);
static literal_t *new_null_literal(parser_ctx_t*);

typedef struct _property_list_t {
    property_definition_t *head;
    property_definition_t *tail;
} property_list_t;

static property_definition_t *new_property_definition(parser_ctx_t *ctx, property_definition_type_t,
                                                      literal_t *name, expression_t *value);
static property_list_t *new_property_list(parser_ctx_t*,property_definition_t*);
static property_list_t *property_list_add(parser_ctx_t*,property_list_t*,property_definition_t*);

typedef struct _element_list_t {
    array_element_t *head;
    array_element_t *tail;
} element_list_t;

static element_list_t *new_element_list(parser_ctx_t*,int,expression_t*);
static element_list_t *element_list_add(parser_ctx_t*,element_list_t*,int,expression_t*);

typedef struct _argument_list_t {
    argument_t *head;
    argument_t *tail;
} argument_list_t;

static argument_list_t *new_argument_list(parser_ctx_t*,expression_t*);
static argument_list_t *argument_list_add(parser_ctx_t*,argument_list_t*,expression_t*);

typedef struct _case_list_t {
    case_clausule_t *head;
    case_clausule_t *tail;
} case_list_t;

typedef struct _statement_list_t {
   statement_t *head;
   statement_t *tail;
} statement_list_t;

static catch_block_t *new_catch_block(parser_ctx_t*,const WCHAR*,statement_t*);
static case_clausule_t *new_case_clausule(parser_ctx_t*,unsigned,expression_t*,statement_list_t*);
static case_list_t *new_case_list(parser_ctx_t*,case_clausule_t*);
static case_list_t *case_list_add(parser_ctx_t*,case_list_t*,case_clausule_t*);
static case_clausule_t *new_case_block(parser_ctx_t*,case_list_t*,case_clausule_t*,case_list_t*);

typedef struct _variable_list_t {
    variable_declaration_t *head;
    variable_declaration_t *tail;
} variable_list_t;

static variable_declaration_t *new_variable_declaration(parser_ctx_t*,const WCHAR*,expression_t*);
static variable_list_t *new_variable_list(parser_ctx_t*,variable_declaration_t*);
static variable_list_t *variable_list_add(parser_ctx_t*,variable_list_t*,variable_declaration_t*);

static void *new_statement(parser_ctx_t*,statement_type_t,size_t,unsigned);
static statement_t *new_block_statement(parser_ctx_t*,unsigned,statement_list_t*);
static statement_t *new_var_statement(parser_ctx_t*,BOOL,BOOL,unsigned,variable_list_t*);
static statement_t *new_expression_statement(parser_ctx_t*,unsigned,expression_t*);
static statement_t *new_if_statement(parser_ctx_t*,unsigned,expression_t*,statement_t*,statement_t*);
static statement_t *new_while_statement(parser_ctx_t*,unsigned,BOOL,expression_t*,statement_t*);
static statement_t *new_for_statement(parser_ctx_t*,unsigned,variable_declaration_t*,expression_t*,expression_t*,unsigned,
                                      expression_t*,unsigned,statement_t*);
static statement_t *new_forin_statement(parser_ctx_t*,unsigned,variable_declaration_t*,expression_t*,expression_t*,statement_t*);
static statement_t *new_continue_statement(parser_ctx_t*,unsigned,const WCHAR*);
static statement_t *new_break_statement(parser_ctx_t*,unsigned,const WCHAR*);
static statement_t *new_return_statement(parser_ctx_t*,unsigned,expression_t*);
static statement_t *new_with_statement(parser_ctx_t*,unsigned,expression_t*,statement_t*);
static statement_t *new_labelled_statement(parser_ctx_t*,unsigned,const WCHAR*,statement_t*);
static statement_t *new_switch_statement(parser_ctx_t*,unsigned,expression_t*,case_clausule_t*);
static statement_t *new_throw_statement(parser_ctx_t*,unsigned,expression_t*);
static statement_t *new_try_statement(parser_ctx_t*,statement_t*,catch_block_t*,statement_t*,unsigned);

static statement_list_t *new_statement_list(parser_ctx_t*,statement_t*);
static statement_list_t *statement_list_add(statement_list_t*,statement_t*);

typedef struct _parameter_list_t {
    parameter_t *head;
    parameter_t *tail;
} parameter_list_t;

static parameter_list_t *new_parameter_list(parser_ctx_t*,const WCHAR*);
static parameter_list_t *parameter_list_add(parser_ctx_t*,parameter_list_t*,const WCHAR*);

static void *new_expression(parser_ctx_t *ctx,expression_type_t,size_t);
static expression_t *new_function_expression(parser_ctx_t*,const WCHAR*,parameter_list_t*,
        statement_list_t*,const WCHAR*,const WCHAR*,DWORD);
static expression_t *new_binary_expression(parser_ctx_t*,expression_type_t,expression_t*,expression_t*);
static expression_t *new_unary_expression(parser_ctx_t*,expression_type_t,expression_t*);
static expression_t *new_conditional_expression(parser_ctx_t*,expression_t*,expression_t*,expression_t*);
static expression_t *new_member_expression(parser_ctx_t*,expression_t*,const WCHAR*);
static expression_t *new_new_expression(parser_ctx_t*,expression_t*,argument_list_t*);
static expression_t *new_call_expression(parser_ctx_t*,expression_t*,argument_list_t*);
static expression_t *new_identifier_expression(parser_ctx_t*,const WCHAR*);
static expression_t *new_literal_expression(parser_ctx_t*,literal_t*);
static expression_t *new_array_literal_expression(parser_ctx_t*,element_list_t*,int);
static expression_t *new_prop_and_value_expression(parser_ctx_t*,property_list_t*);

#define PARSER_LTYPE unsigned
#define YYLLOC_DEFAULT(Cur, Rhs, N) Cur = YYRHSLOC((Rhs), (N) ? 1 : 0)


#line 195 "parser.tab.c"

# ifndef YY_CAST
#  ifdef __cplusplus
#   define YY_CAST(Type, Val) static_cast<Type> (Val)
#   define YY_REINTERPRET_CAST(Type, Val) reinterpret_cast<Type> (Val)
#  else
#   define YY_CAST(Type, Val) ((Type) (Val))
#   define YY_REINTERPRET_CAST(Type, Val) ((Type) (Val))
#  endif
# endif
# ifndef YY_NULLPTR
#  if defined __cplusplus
#   if 201103L <= __cplusplus
#    define YY_NULLPTR nullptr
#   else
#    define YY_NULLPTR 0
#   endif
#  else
#   define YY_NULLPTR ((void*)0)
#  endif
# endif

#include "parser.tab.h"
/* Symbol kind.  */
enum yysymbol_kind_t
{
  YYSYMBOL_YYEMPTY = -2,
  YYSYMBOL_YYEOF = 0,                      /* "end of file"  */
  YYSYMBOL_YYerror = 1,                    /* error  */
  YYSYMBOL_YYUNDEF = 2,                    /* "invalid token"  */
  YYSYMBOL_kBREAK = 3,                     /* kBREAK  */
  YYSYMBOL_kCASE = 4,                      /* kCASE  */
  YYSYMBOL_kCATCH = 5,                     /* kCATCH  */
  YYSYMBOL_kCONST = 6,                     /* kCONST  */
  YYSYMBOL_kCONTINUE = 7,                  /* kCONTINUE  */
  YYSYMBOL_kDEFAULT = 8,                   /* kDEFAULT  */
  YYSYMBOL_kDELETE = 9,                    /* kDELETE  */
  YYSYMBOL_kDO = 10,                       /* kDO  */
  YYSYMBOL_kELSE = 11,                     /* kELSE  */
  YYSYMBOL_kFUNCTION = 12,                 /* kFUNCTION  */
  YYSYMBOL_kIF = 13,                       /* kIF  */
  YYSYMBOL_kFINALLY = 14,                  /* kFINALLY  */
  YYSYMBOL_kFOR = 15,                      /* kFOR  */
  YYSYMBOL_kGET = 16,                      /* kGET  */
  YYSYMBOL_kIN = 17,                       /* kIN  */
  YYSYMBOL_kLET = 18,                      /* kLET  */
  YYSYMBOL_kSET = 19,                      /* kSET  */
  YYSYMBOL_kINSTANCEOF = 20,               /* kINSTANCEOF  */
  YYSYMBOL_kNEW = 21,                      /* kNEW  */
  YYSYMBOL_kNULL = 22,                     /* kNULL  */
  YYSYMBOL_kRETURN = 23,                   /* kRETURN  */
  YYSYMBOL_kSWITCH = 24,                   /* kSWITCH  */
  YYSYMBOL_kTHIS = 25,                     /* kTHIS  */
  YYSYMBOL_kTHROW = 26,                    /* kTHROW  */
  YYSYMBOL_kTRUE = 27,                     /* kTRUE  */
  YYSYMBOL_kFALSE = 28,                    /* kFALSE  */
  YYSYMBOL_kTRY = 29,                      /* kTRY  */
  YYSYMBOL_kTYPEOF = 30,                   /* kTYPEOF  */
  YYSYMBOL_kVAR = 31,                      /* kVAR  */
  YYSYMBOL_kVOID = 32,                     /* kVOID  */
  YYSYMBOL_kWHILE = 33,                    /* kWHILE  */
  YYSYMBOL_kWITH = 34,                     /* kWITH  */
  YYSYMBOL_tANDAND = 35,                   /* tANDAND  */
  YYSYMBOL_tOROR = 36,                     /* tOROR  */
  YYSYMBOL_tINC = 37,                      /* tINC  */
  YYSYMBOL_tDEC = 38,                      /* tDEC  */
  YYSYMBOL_tHTMLCOMMENT = 39,              /* tHTMLCOMMENT  */
  YYSYMBOL_kDIVEQ = 40,                    /* kDIVEQ  */
  YYSYMBOL_kDCOL = 41,                     /* kDCOL  */
  YYSYMBOL_tIdentifier = 42,               /* tIdentifier  */
  YYSYMBOL_tAssignOper = 43,               /* tAssignOper  */
  YYSYMBOL_tEqOper = 44,                   /* tEqOper  */
  YYSYMBOL_tShiftOper = 45,                /* tShiftOper  */
  YYSYMBOL_tRelOper = 46,                  /* tRelOper  */
  YYSYMBOL_tNumericLiteral = 47,           /* tNumericLiteral  */
  YYSYMBOL_tBooleanLiteral = 48,           /* tBooleanLiteral  */
  YYSYMBOL_tStringLiteral = 49,            /* tStringLiteral  */
  YYSYMBOL_LOWER_THAN_ELSE = 50,           /* LOWER_THAN_ELSE  */
  YYSYMBOL_51_ = 51,                       /* ':'  */
  YYSYMBOL_52_ = 52,                       /* '{'  */
  YYSYMBOL_53_ = 53,                       /* '}'  */
  YYSYMBOL_54_ = 54,                       /* '.'  */
  YYSYMBOL_55_ = 55,                       /* ','  */
  YYSYMBOL_56_ = 56,                       /* '='  */
  YYSYMBOL_57_ = 57,                       /* ';'  */
  YYSYMBOL_58_ = 58,                       /* '?'  */
  YYSYMBOL_59_ = 59,                       /* '|'  */
  YYSYMBOL_60_ = 60,                       /* '^'  */
  YYSYMBOL_61_ = 61,                       /* '&'  */
  YYSYMBOL_62_ = 62,                       /* '+'  */
  YYSYMBOL_63_ = 63,                       /* '-'  */
  YYSYMBOL_64_ = 64,                       /* '*'  */
  YYSYMBOL_65_ = 65,                       /* '/'  */
  YYSYMBOL_66_ = 66,                       /* '%'  */
  YYSYMBOL_67_ = 67,                       /* '~'  */
  YYSYMBOL_68_ = 68,                       /* '!'  */
  YYSYMBOL_69_ = 69,                       /* '['  */
  YYSYMBOL_70_ = 70,                       /* ']'  */
  YYSYMBOL_71_ = 71,                       /* '('  */
  YYSYMBOL_72_ = 72,                       /* ')'  */
  YYSYMBOL_YYACCEPT = 73,                  /* $accept  */
  YYSYMBOL_Script = 74,                    /* Script  */
  YYSYMBOL_ScriptBody = 75,                /* ScriptBody  */
  YYSYMBOL_HtmlComment = 76,               /* HtmlComment  */
  YYSYMBOL_FunctionStatementList = 77,     /* FunctionStatementList  */
  YYSYMBOL_FunctionExpression = 78,        /* FunctionExpression  */
  YYSYMBOL_FunctionBody = 79,              /* FunctionBody  */
  YYSYMBOL_FormalParameterList = 80,       /* FormalParameterList  */
  YYSYMBOL_FormalParameterList_opt = 81,   /* FormalParameterList_opt  */
  YYSYMBOL_Statement = 82,                 /* Statement  */
  YYSYMBOL_Declaration = 83,               /* Declaration  */
  YYSYMBOL_StatementListItem = 84,         /* StatementListItem  */
  YYSYMBOL_StatementList = 85,             /* StatementList  */
  YYSYMBOL_StatementList_opt = 86,         /* StatementList_opt  */
  YYSYMBOL_Block = 87,                     /* Block  */
  YYSYMBOL_LexicalDeclaration = 88,        /* LexicalDeclaration  */
  YYSYMBOL_LexicalDeclarationNoIn = 89,    /* LexicalDeclarationNoIn  */
  YYSYMBOL_VariableStatement = 90,         /* VariableStatement  */
  YYSYMBOL_VariableDeclarationList = 91,   /* VariableDeclarationList  */
  YYSYMBOL_VariableDeclarationListNoIn = 92, /* VariableDeclarationListNoIn  */
  YYSYMBOL_VariableDeclaration = 93,       /* VariableDeclaration  */
  YYSYMBOL_VariableDeclarationNoIn = 94,   /* VariableDeclarationNoIn  */
  YYSYMBOL_Initialiser_opt = 95,           /* Initialiser_opt  */
  YYSYMBOL_Initialiser = 96,               /* Initialiser  */
  YYSYMBOL_InitialiserNoIn_opt = 97,       /* InitialiserNoIn_opt  */
  YYSYMBOL_InitialiserNoIn = 98,           /* InitialiserNoIn  */
  YYSYMBOL_EmptyStatement = 99,            /* EmptyStatement  */
  YYSYMBOL_ExpressionStatement = 100,      /* ExpressionStatement  */
  YYSYMBOL_IfStatement = 101,              /* IfStatement  */
  YYSYMBOL_IterationStatement = 102,       /* IterationStatement  */
  YYSYMBOL_103_1 = 103,                    /* $@1  */
  YYSYMBOL_104_2 = 104,                    /* $@2  */
  YYSYMBOL_105_3 = 105,                    /* $@3  */
  YYSYMBOL_106_4 = 106,                    /* $@4  */
  YYSYMBOL_107_5 = 107,                    /* $@5  */
  YYSYMBOL_108_6 = 108,                    /* $@6  */
  YYSYMBOL_ContinueStatement = 109,        /* ContinueStatement  */
  YYSYMBOL_BreakStatement = 110,           /* BreakStatement  */
  YYSYMBOL_ReturnStatement = 111,          /* ReturnStatement  */
  YYSYMBOL_WithStatement = 112,            /* WithStatement  */
  YYSYMBOL_LabelledStatement = 113,        /* LabelledStatement  */
  YYSYMBOL_SwitchStatement = 114,          /* SwitchStatement  */
  YYSYMBOL_CaseBlock = 115,                /* CaseBlock  */
  YYSYMBOL_CaseClausules_opt = 116,        /* CaseClausules_opt  */
  YYSYMBOL_CaseClausules = 117,            /* CaseClausules  */
  YYSYMBOL_CaseClausule = 118,             /* CaseClausule  */
  YYSYMBOL_DefaultClausule = 119,          /* DefaultClausule  */
  YYSYMBOL_ThrowStatement = 120,           /* ThrowStatement  */
  YYSYMBOL_TryStatement = 121,             /* TryStatement  */
  YYSYMBOL_Catch = 122,                    /* Catch  */
  YYSYMBOL_Finally = 123,                  /* Finally  */
  YYSYMBOL_Expression_opt = 124,           /* Expression_opt  */
  YYSYMBOL_Expression_err = 125,           /* Expression_err  */
  YYSYMBOL_Expression = 126,               /* Expression  */
  YYSYMBOL_ExpressionNoIn_opt = 127,       /* ExpressionNoIn_opt  */
  YYSYMBOL_ExpressionNoIn = 128,           /* ExpressionNoIn  */
  YYSYMBOL_AssignOper = 129,               /* AssignOper  */
  YYSYMBOL_AssignmentExpression = 130,     /* AssignmentExpression  */
  YYSYMBOL_AssignmentExpressionNoIn = 131, /* AssignmentExpressionNoIn  */
  YYSYMBOL_ConditionalExpression = 132,    /* ConditionalExpression  */
  YYSYMBOL_ConditionalExpressionNoIn = 133, /* ConditionalExpressionNoIn  */
  YYSYMBOL_LogicalORExpression = 134,      /* LogicalORExpression  */
  YYSYMBOL_LogicalORExpressionNoIn = 135,  /* LogicalORExpressionNoIn  */
  YYSYMBOL_LogicalANDExpression = 136,     /* LogicalANDExpression  */
  YYSYMBOL_LogicalANDExpressionNoIn = 137, /* LogicalANDExpressionNoIn  */
  YYSYMBOL_BitwiseORExpression = 138,      /* BitwiseORExpression  */
  YYSYMBOL_BitwiseORExpressionNoIn = 139,  /* BitwiseORExpressionNoIn  */
  YYSYMBOL_BitwiseXORExpression = 140,     /* BitwiseXORExpression  */
  YYSYMBOL_BitwiseXORExpressionNoIn = 141, /* BitwiseXORExpressionNoIn  */
  YYSYMBOL_BitwiseANDExpression = 142,     /* BitwiseANDExpression  */
  YYSYMBOL_BitwiseANDExpressionNoIn = 143, /* BitwiseANDExpressionNoIn  */
  YYSYMBOL_EqualityExpression = 144,       /* EqualityExpression  */
  YYSYMBOL_EqualityExpressionNoIn = 145,   /* EqualityExpressionNoIn  */
  YYSYMBOL_RelationalExpression = 146,     /* RelationalExpression  */
  YYSYMBOL_RelationalExpressionNoIn = 147, /* RelationalExpressionNoIn  */
  YYSYMBOL_ShiftExpression = 148,          /* ShiftExpression  */
  YYSYMBOL_AdditiveExpression = 149,       /* AdditiveExpression  */
  YYSYMBOL_MultiplicativeExpression = 150, /* MultiplicativeExpression  */
  YYSYMBOL_UnaryExpression = 151,          /* UnaryExpression  */
  YYSYMBOL_PostfixExpression = 152,        /* PostfixExpression  */
  YYSYMBOL_LeftHandSideExpression = 153,   /* LeftHandSideExpression  */
  YYSYMBOL_NewExpression = 154,            /* NewExpression  */
  YYSYMBOL_MemberExpression = 155,         /* MemberExpression  */
  YYSYMBOL_CallExpression = 156,           /* CallExpression  */
  YYSYMBOL_Arguments = 157,                /* Arguments  */
  YYSYMBOL_ArgumentList = 158,             /* ArgumentList  */
  YYSYMBOL_PrimaryExpression = 159,        /* PrimaryExpression  */
  YYSYMBOL_ArrayLiteral = 160,             /* ArrayLiteral  */
  YYSYMBOL_ElementList = 161,              /* ElementList  */
  YYSYMBOL_Elision = 162,                  /* Elision  */
  YYSYMBOL_Elision_opt = 163,              /* Elision_opt  */
  YYSYMBOL_ObjectLiteral = 164,            /* ObjectLiteral  */
  YYSYMBOL_PropertyNameAndValueList = 165, /* PropertyNameAndValueList  */
  YYSYMBOL_PropertyDefinition = 166,       /* PropertyDefinition  */
  YYSYMBOL_GetterSetterMethod = 167,       /* GetterSetterMethod  */
  YYSYMBOL_PropertyName = 168,             /* PropertyName  */
  YYSYMBOL_Identifier_opt = 169,           /* Identifier_opt  */
  YYSYMBOL_Identifier = 170,               /* Identifier  */
  YYSYMBOL_IdentifierName = 171,           /* IdentifierName  */
  YYSYMBOL_ReservedAsIdentifier = 172,     /* ReservedAsIdentifier  */
  YYSYMBOL_ES5Keyword = 173,               /* ES5Keyword  */
  YYSYMBOL_Literal = 174,                  /* Literal  */
  YYSYMBOL_BooleanLiteral = 175,           /* BooleanLiteral  */
  YYSYMBOL_semicolon_opt = 176,            /* semicolon_opt  */
  YYSYMBOL_left_bracket = 177,             /* left_bracket  */
  YYSYMBOL_right_bracket = 178,            /* right_bracket  */
  YYSYMBOL_semicolon = 179                 /* semicolon  */
};
typedef enum yysymbol_kind_t yysymbol_kind_t;




#ifdef short
# undef short
#endif

/* On compilers that do not define __PTRDIFF_MAX__ etc., make sure
   <limits.h> and (if available) <stdint.h> are included
   so that the code can choose integer types of a good width.  */

#ifndef __PTRDIFF_MAX__
# include <limits.h> /* INFRINGES ON USER NAME SPACE */
# if defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stdint.h> /* INFRINGES ON USER NAME SPACE */
#  define YY_STDINT_H
# endif
#endif

/* Narrow types that promote to a signed type and that can represent a
   signed or unsigned integer of at least N bits.  In tables they can
   save space and decrease cache pressure.  Promoting to a signed type
   helps avoid bugs in integer arithmetic.  */

#ifdef __INT_LEAST8_MAX__
typedef __INT_LEAST8_TYPE__ yytype_int8;
#elif defined YY_STDINT_H
typedef int_least8_t yytype_int8;
#else
typedef signed char yytype_int8;
#endif

#ifdef __INT_LEAST16_MAX__
typedef __INT_LEAST16_TYPE__ yytype_int16;
#elif defined YY_STDINT_H
typedef int_least16_t yytype_int16;
#else
typedef short yytype_int16;
#endif

/* Work around bug in HP-UX 11.23, which defines these macros
   incorrectly for preprocessor constants.  This workaround can likely
   be removed in 2023, as HPE has promised support for HP-UX 11.23
   (aka HP-UX 11i v2) only through the end of 2022; see Table 2 of
   <https://h20195.www2.hpe.com/V2/getpdf.aspx/4AA4-7673ENW.pdf>.  */
#ifdef __hpux
# undef UINT_LEAST8_MAX
# undef UINT_LEAST16_MAX
# define UINT_LEAST8_MAX 255
# define UINT_LEAST16_MAX 65535
#endif

#if defined __UINT_LEAST8_MAX__ && __UINT_LEAST8_MAX__ <= __INT_MAX__
typedef __UINT_LEAST8_TYPE__ yytype_uint8;
#elif (!defined __UINT_LEAST8_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST8_MAX <= INT_MAX)
typedef uint_least8_t yytype_uint8;
#elif !defined __UINT_LEAST8_MAX__ && UCHAR_MAX <= INT_MAX
typedef unsigned char yytype_uint8;
#else
typedef short yytype_uint8;
#endif

#if defined __UINT_LEAST16_MAX__ && __UINT_LEAST16_MAX__ <= __INT_MAX__
typedef __UINT_LEAST16_TYPE__ yytype_uint16;
#elif (!defined __UINT_LEAST16_MAX__ && defined YY_STDINT_H \
       && UINT_LEAST16_MAX <= INT_MAX)
typedef uint_least16_t yytype_uint16;
#elif !defined __UINT_LEAST16_MAX__ && USHRT_MAX <= INT_MAX
typedef unsigned short yytype_uint16;
#else
typedef int yytype_uint16;
#endif

#ifndef YYPTRDIFF_T
# if defined __PTRDIFF_TYPE__ && defined __PTRDIFF_MAX__
#  define YYPTRDIFF_T __PTRDIFF_TYPE__
#  define YYPTRDIFF_MAXIMUM __PTRDIFF_MAX__
# elif defined PTRDIFF_MAX
#  ifndef ptrdiff_t
#   include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  endif
#  define YYPTRDIFF_T ptrdiff_t
#  define YYPTRDIFF_MAXIMUM PTRDIFF_MAX
# else
#  define YYPTRDIFF_T long
#  define YYPTRDIFF_MAXIMUM LONG_MAX
# endif
#endif

#ifndef YYSIZE_T
# ifdef __SIZE_TYPE__
#  define YYSIZE_T __SIZE_TYPE__
# elif defined size_t
#  define YYSIZE_T size_t
# elif defined __STDC_VERSION__ && 199901 <= __STDC_VERSION__
#  include <stddef.h> /* INFRINGES ON USER NAME SPACE */
#  define YYSIZE_T size_t
# else
#  define YYSIZE_T unsigned
# endif
#endif

#define YYSIZE_MAXIMUM                                  \
  YY_CAST (YYPTRDIFF_T,                                 \
           (YYPTRDIFF_MAXIMUM < YY_CAST (YYSIZE_T, -1)  \
            ? YYPTRDIFF_MAXIMUM                         \
            : YY_CAST (YYSIZE_T, -1)))

#define YYSIZEOF(X) YY_CAST (YYPTRDIFF_T, sizeof (X))


/* Stored state numbers (used for stacks). */
typedef yytype_int16 yy_state_t;

/* State numbers in computations.  */
typedef int yy_state_fast_t;

#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> /* INFRINGES ON USER NAME SPACE */
#   define YY_(Msgid) dgettext ("bison-runtime", Msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(Msgid) Msgid
# endif
#endif


#ifndef YY_ATTRIBUTE_PURE
# if defined __GNUC__ && 2 < __GNUC__ + (96 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_PURE __attribute__ ((__pure__))
# else
#  define YY_ATTRIBUTE_PURE
# endif
#endif

#ifndef YY_ATTRIBUTE_UNUSED
# if defined __GNUC__ && 2 < __GNUC__ + (7 <= __GNUC_MINOR__)
#  define YY_ATTRIBUTE_UNUSED __attribute__ ((__unused__))
# else
#  define YY_ATTRIBUTE_UNUSED
# endif
#endif

/* Suppress unused-variable warnings by "using" E.  */
#if ! defined lint || defined __GNUC__
# define YY_USE(E) ((void) (E))
#else
# define YY_USE(E) /* empty */
#endif

/* Suppress an incorrect diagnostic about yylval being uninitialized.  */
#if defined __GNUC__ && ! defined __ICC && 406 <= __GNUC__ * 100 + __GNUC_MINOR__
# if __GNUC__ * 100 + __GNUC_MINOR__ < 407
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")
# else
#  define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN                           \
    _Pragma ("GCC diagnostic push")                                     \
    _Pragma ("GCC diagnostic ignored \"-Wuninitialized\"")              \
    _Pragma ("GCC diagnostic ignored \"-Wmaybe-uninitialized\"")
# endif
# define YY_IGNORE_MAYBE_UNINITIALIZED_END      \
    _Pragma ("GCC diagnostic pop")
#else
# define YY_INITIAL_VALUE(Value) Value
#endif
#ifndef YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
# define YY_IGNORE_MAYBE_UNINITIALIZED_END
#endif
#ifndef YY_INITIAL_VALUE
# define YY_INITIAL_VALUE(Value) /* Nothing. */
#endif

#if defined __cplusplus && defined __GNUC__ && ! defined __ICC && 6 <= __GNUC__
# define YY_IGNORE_USELESS_CAST_BEGIN                          \
    _Pragma ("GCC diagnostic push")                            \
    _Pragma ("GCC diagnostic ignored \"-Wuseless-cast\"")
# define YY_IGNORE_USELESS_CAST_END            \
    _Pragma ("GCC diagnostic pop")
#endif
#ifndef YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_BEGIN
# define YY_IGNORE_USELESS_CAST_END
#endif


#define YY_ASSERT(E) ((void) (0 && (E)))

#if !defined yyoverflow

/* The parser invokes alloca or malloc; define the necessary symbols.  */

# ifdef YYSTACK_USE_ALLOCA
#  if YYSTACK_USE_ALLOCA
#   ifdef __GNUC__
#    define YYSTACK_ALLOC __builtin_alloca
#   elif defined __BUILTIN_VA_ARG_INCR
#    include <alloca.h> /* INFRINGES ON USER NAME SPACE */
#   elif defined _AIX
#    define YYSTACK_ALLOC __alloca
#   elif defined _MSC_VER
#    include <malloc.h> /* INFRINGES ON USER NAME SPACE */
#    define alloca _alloca
#   else
#    define YYSTACK_ALLOC alloca
#    if ! defined _ALLOCA_H && ! defined EXIT_SUCCESS
#     include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
      /* Use EXIT_SUCCESS as a witness for stdlib.h.  */
#     ifndef EXIT_SUCCESS
#      define EXIT_SUCCESS 0
#     endif
#    endif
#   endif
#  endif
# endif

# ifdef YYSTACK_ALLOC
   /* Pacify GCC's 'empty if-body' warning.  */
#  define YYSTACK_FREE(Ptr) do { /* empty */; } while (0)
#  ifndef YYSTACK_ALLOC_MAXIMUM
    /* The OS might guarantee only one guard page at the bottom of the stack,
       and a page size can be as small as 4096 bytes.  So we cannot safely
       invoke alloca (N) if N exceeds 4096.  Use a slightly smaller number
       to allow for a few compiler-allocated temporary stack slots.  */
#   define YYSTACK_ALLOC_MAXIMUM 4032 /* reasonable circa 2006 */
#  endif
# else
#  define YYSTACK_ALLOC YYMALLOC
#  define YYSTACK_FREE YYFREE
#  ifndef YYSTACK_ALLOC_MAXIMUM
#   define YYSTACK_ALLOC_MAXIMUM YYSIZE_MAXIMUM
#  endif
#  if (defined __cplusplus && ! defined EXIT_SUCCESS \
       && ! ((defined YYMALLOC || defined malloc) \
             && (defined YYFREE || defined free)))
#   include <stdlib.h> /* INFRINGES ON USER NAME SPACE */
#   ifndef EXIT_SUCCESS
#    define EXIT_SUCCESS 0
#   endif
#  endif
#  ifndef YYMALLOC
#   define YYMALLOC malloc
#   if ! defined malloc && ! defined EXIT_SUCCESS
void *malloc (YYSIZE_T); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
#  ifndef YYFREE
#   define YYFREE free
#   if ! defined free && ! defined EXIT_SUCCESS
void free (void *); /* INFRINGES ON USER NAME SPACE */
#   endif
#  endif
# endif
#endif /* !defined yyoverflow */

#if (! defined yyoverflow \
     && (! defined __cplusplus \
         || (defined PARSER_LTYPE_IS_TRIVIAL && PARSER_LTYPE_IS_TRIVIAL \
             && defined PARSER_STYPE_IS_TRIVIAL && PARSER_STYPE_IS_TRIVIAL)))

/* A type that is properly aligned for any stack member.  */
union yyalloc
{
  yy_state_t yyss_alloc;
  YYSTYPE yyvs_alloc;
  YYLTYPE yyls_alloc;
};

/* The size of the maximum gap between one aligned stack and the next.  */
# define YYSTACK_GAP_MAXIMUM (YYSIZEOF (union yyalloc) - 1)

/* The size of an array large to enough to hold all stacks, each with
   N elements.  */
# define YYSTACK_BYTES(N) \
     ((N) * (YYSIZEOF (yy_state_t) + YYSIZEOF (YYSTYPE) \
             + YYSIZEOF (YYLTYPE)) \
      + 2 * YYSTACK_GAP_MAXIMUM)

# define YYCOPY_NEEDED 1

/* Relocate STACK from its old location to the new one.  The
   local variables YYSIZE and YYSTACKSIZE give the old and new number of
   elements in the stack, and YYPTR gives the new location of the
   stack.  Advance YYPTR to a properly aligned location for the next
   stack.  */
# define YYSTACK_RELOCATE(Stack_alloc, Stack)                           \
    do                                                                  \
      {                                                                 \
        YYPTRDIFF_T yynewbytes;                                         \
        YYCOPY (&yyptr->Stack_alloc, Stack, yysize);                    \
        Stack = &yyptr->Stack_alloc;                                    \
        yynewbytes = yystacksize * YYSIZEOF (*Stack) + YYSTACK_GAP_MAXIMUM; \
        yyptr += yynewbytes / YYSIZEOF (*yyptr);                        \
      }                                                                 \
    while (0)

#endif

#if defined YYCOPY_NEEDED && YYCOPY_NEEDED
/* Copy COUNT objects from SRC to DST.  The source and destination do
   not overlap.  */
# ifndef YYCOPY
#  if defined __GNUC__ && 1 < __GNUC__
#   define YYCOPY(Dst, Src, Count) \
      __builtin_memcpy (Dst, Src, YY_CAST (YYSIZE_T, (Count)) * sizeof (*(Src)))
#  else
#   define YYCOPY(Dst, Src, Count)              \
      do                                        \
        {                                       \
          YYPTRDIFF_T yyi;                      \
          for (yyi = 0; yyi < (Count); yyi++)   \
            (Dst)[yyi] = (Src)[yyi];            \
        }                                       \
      while (0)
#  endif
# endif
#endif /* !YYCOPY_NEEDED */

/* YYFINAL -- State number of the termination state.  */
#define YYFINAL  189
/* YYLAST -- Last index in YYTABLE.  */
#define YYLAST   1673

/* YYNTOKENS -- Number of terminals.  */
#define YYNTOKENS  73
/* YYNNTS -- Number of nonterminals.  */
#define YYNNTS  107
/* YYNRULES -- Number of rules.  */
#define YYNRULES  275
/* YYNSTATES -- Number of states.  */
#define YYNSTATES  506

/* YYMAXUTOK -- Last valid token kind.  */
#define YYMAXUTOK   305


/* YYTRANSLATE(TOKEN-NUM) -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex, with out-of-bounds checking.  */
#define YYTRANSLATE(YYX)                                \
  (0 <= (YYX) && (YYX) <= YYMAXUTOK                     \
   ? YY_CAST (yysymbol_kind_t, yytranslate[YYX])        \
   : YYSYMBOL_YYUNDEF)

/* YYTRANSLATE[TOKEN-NUM] -- Symbol number corresponding to TOKEN-NUM
   as returned by yylex.  */
static const yytype_int8 yytranslate[] =
{
       0,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    68,     2,     2,     2,    66,    61,     2,
      71,    72,    64,    62,    55,    63,    54,    65,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,    51,    57,
       2,    56,     2,    58,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,    69,     2,    70,    60,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,    52,    59,    53,    67,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     2,
       2,     2,     2,     2,     2,     2,     1,     2,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19,    20,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      35,    36,    37,    38,    39,    40,    41,    42,    43,    44,
      45,    46,    47,    48,    49,    50
};

#if PARSER_DEBUG
/* YYRLINE[YYN] -- Source line where rule number YYN was defined.  */
static const yytype_int16 yyrline[] =
{
       0,   254,   254,   259,   262,   263,   267,   271,   273,   275,
     281,   287,   291,   292,   297,   298,   302,   303,   304,   305,
     306,   307,   308,   309,   310,   311,   312,   313,   314,   315,
     316,   320,   324,   325,   329,   330,   335,   336,   340,   341,
     345,   347,   360,   362,   375,   380,   381,   386,   388,   393,
     398,   403,   404,   408,   413,   414,   418,   423,   427,   432,
     434,   439,   441,   444,   446,   443,   450,   452,   449,   455,
     457,   460,   462,   459,   469,   474,   479,   484,   489,   496,
     497,   498,   502,   507,   509,   514,   515,   519,   520,   525,
     530,   535,   540,   541,   542,   547,   552,   556,   557,   560,
     561,   565,   566,   571,   572,   576,   578,   582,   583,   587,
     588,   590,   595,   597,   599,   604,   605,   610,   612,   617,
     618,   623,   625,   630,   631,   636,   638,   643,   644,   649,
     651,   656,   657,   662,   664,   669,   670,   675,   677,   682,
     683,   688,   689,   694,   695,   697,   699,   704,   705,   707,
     712,   713,   718,   720,   722,   727,   728,   730,   732,   737,
     738,   740,   741,   743,   744,   745,   746,   747,   748,   752,
     754,   756,   762,   763,   767,   768,   772,   773,   774,   776,
     778,   783,   785,   787,   789,   794,   795,   799,   800,   805,
     807,   808,   809,   810,   811,   812,   813,   814,   818,   819,
     820,   821,   826,   828,   833,   834,   838,   839,   843,   844,
     846,   858,   859,   864,   866,   868,   872,   877,   878,   879,
     883,   884,   887,   888,   892,   893,   905,   906,   907,   908,
     909,   910,   911,   912,   913,   914,   915,   916,   917,   918,
     919,   920,   921,   922,   923,   924,   925,   926,   927,   928,
     929,   930,   931,   932,   933,   934,   937,   938,   939,   943,
     944,   945,   946,   947,   949,   954,   955,   956,   959,   960,
     963,   964,   967,   968,   971,   972
};
#endif

/** Accessing symbol of state STATE.  */
#define YY_ACCESSING_SYMBOL(State) YY_CAST (yysymbol_kind_t, yystos[State])

#if PARSER_DEBUG || 0
/* The user-facing name of the symbol whose (internal) number is
   YYSYMBOL.  No bounds checking.  */
static const char *yysymbol_name (yysymbol_kind_t yysymbol) YY_ATTRIBUTE_UNUSED;

/* YYTNAME[SYMBOL-NUM] -- String name of the symbol SYMBOL-NUM.
   First, the terminals, then, starting at YYNTOKENS, nonterminals.  */
static const char *const yytname[] =
{
  "\"end of file\"", "error", "\"invalid token\"", "kBREAK", "kCASE",
  "kCATCH", "kCONST", "kCONTINUE", "kDEFAULT", "kDELETE", "kDO", "kELSE",
  "kFUNCTION", "kIF", "kFINALLY", "kFOR", "kGET", "kIN", "kLET", "kSET",
  "kINSTANCEOF", "kNEW", "kNULL", "kRETURN", "kSWITCH", "kTHIS", "kTHROW",
  "kTRUE", "kFALSE", "kTRY", "kTYPEOF", "kVAR", "kVOID", "kWHILE", "kWITH",
  "tANDAND", "tOROR", "tINC", "tDEC", "tHTMLCOMMENT", "kDIVEQ", "kDCOL",
  "tIdentifier", "tAssignOper", "tEqOper", "tShiftOper", "tRelOper",
  "tNumericLiteral", "tBooleanLiteral", "tStringLiteral",
  "LOWER_THAN_ELSE", "':'", "'{'", "'}'", "'.'", "','", "'='", "';'",
  "'?'", "'|'", "'^'", "'&'", "'+'", "'-'", "'*'", "'/'", "'%'", "'~'",
  "'!'", "'['", "']'", "'('", "')'", "$accept", "Script", "ScriptBody",
  "HtmlComment", "FunctionStatementList", "FunctionExpression",
  "FunctionBody", "FormalParameterList", "FormalParameterList_opt",
  "Statement", "Declaration", "StatementListItem", "StatementList",
  "StatementList_opt", "Block", "LexicalDeclaration",
  "LexicalDeclarationNoIn", "VariableStatement", "VariableDeclarationList",
  "VariableDeclarationListNoIn", "VariableDeclaration",
  "VariableDeclarationNoIn", "Initialiser_opt", "Initialiser",
  "InitialiserNoIn_opt", "InitialiserNoIn", "EmptyStatement",
  "ExpressionStatement", "IfStatement", "IterationStatement", "$@1", "$@2",
  "$@3", "$@4", "$@5", "$@6", "ContinueStatement", "BreakStatement",
  "ReturnStatement", "WithStatement", "LabelledStatement",
  "SwitchStatement", "CaseBlock", "CaseClausules_opt", "CaseClausules",
  "CaseClausule", "DefaultClausule", "ThrowStatement", "TryStatement",
  "Catch", "Finally", "Expression_opt", "Expression_err", "Expression",
  "ExpressionNoIn_opt", "ExpressionNoIn", "AssignOper",
  "AssignmentExpression", "AssignmentExpressionNoIn",
  "ConditionalExpression", "ConditionalExpressionNoIn",
  "LogicalORExpression", "LogicalORExpressionNoIn", "LogicalANDExpression",
  "LogicalANDExpressionNoIn", "BitwiseORExpression",
  "BitwiseORExpressionNoIn", "BitwiseXORExpression",
  "BitwiseXORExpressionNoIn", "BitwiseANDExpression",
  "BitwiseANDExpressionNoIn", "EqualityExpression",
  "EqualityExpressionNoIn", "RelationalExpression",
  "RelationalExpressionNoIn", "ShiftExpression", "AdditiveExpression",
  "MultiplicativeExpression", "UnaryExpression", "PostfixExpression",
  "LeftHandSideExpression", "NewExpression", "MemberExpression",
  "CallExpression", "Arguments", "ArgumentList", "PrimaryExpression",
  "ArrayLiteral", "ElementList", "Elision", "Elision_opt", "ObjectLiteral",
  "PropertyNameAndValueList", "PropertyDefinition", "GetterSetterMethod",
  "PropertyName", "Identifier_opt", "Identifier", "IdentifierName",
  "ReservedAsIdentifier", "ES5Keyword", "Literal", "BooleanLiteral",
  "semicolon_opt", "left_bracket", "right_bracket", "semicolon", YY_NULLPTR
};

static const char *
yysymbol_name (yysymbol_kind_t yysymbol)
{
  return yytname[yysymbol];
}
#endif

#define YYPACT_NINF (-312)

#define yypact_value_is_default(Yyn) \
  ((Yyn) == YYPACT_NINF)

#define YYTABLE_NINF (-259)

#define yytable_value_is_error(Yyn) \
  0

/* YYPACT[STATE-NUM] -- Index in YYTABLE of the portion describing
   STATE-NUM.  */
static const yytype_int16 yypact[] =
{
     858,   159,   159,   159,  1261,   921,    92,    69,    69,   -26,
     268,   -19,  1315,  -312,  1261,    69,  -312,  1261,  -312,  -312,
     -11,  1261,   159,  1261,    69,    69,  1261,  1261,  -312,    67,
    -312,  -312,  -312,   657,  -312,  1261,  1261,  -312,  1261,  1261,
     116,  1261,    84,   123,   583,  -312,  -312,  -312,   858,  -312,
    -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,
    -312,  -312,  -312,  -312,  -312,   150,  -312,  -312,   -14,   179,
     149,   164,   158,   193,     7,   188,   140,   295,  -312,  -312,
     227,  -312,   167,   177,  -312,  -312,  -312,  -312,  -312,  -312,
    -312,  -312,  -312,    30,  -312,  -312,   168,  -312,   183,    30,
    -312,  -312,  -312,  -312,  1384,  -312,  -312,   231,   220,   246,
    -312,  -312,    28,   159,   539,   985,   921,   921,   168,   921,
    -312,   167,    30,   222,  1261,   150,   724,    91,  -312,   168,
    -312,   539,  1261,  -312,  -312,   921,   287,  -312,  -312,   159,
     293,  -312,  1261,   921,  -312,   169,    27,  -312,    29,  1486,
    -312,   305,  1535,  -312,  1315,   234,  1137,    44,   237,  1261,
     262,   264,   -11,  1261,   159,  1261,    93,   108,    67,   269,
     271,  1023,   791,   143,  -312,   277,  -312,  -312,  -312,  -312,
    -312,  -312,  -312,  -312,  -312,   127,   208,  1261,   111,  -312,
    -312,  -312,  -312,  -312,  1261,  -312,  -312,  1261,  1261,  1261,
    1261,  1261,  1261,  1261,  1261,  1261,  1261,  1261,  1261,  1261,
    1261,  1261,  1261,  -312,  -312,  -312,  -312,  1261,  1261,  1631,
    1261,  1076,  -312,  1631,  1261,  -312,  -312,   159,  -312,  1261,
    -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,
    -312,  1584,  1584,  -312,  -312,  -312,  -312,  -312,  -312,  -312,
    -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,
    -312,    69,   159,   159,   159,   278,    20,  -312,  -312,    20,
     222,   159,   159,   159,  -312,  -312,   281,  -312,  -312,     1,
     304,   286,   291,   285,   308,   138,   188,   189,  -312,  -312,
    -312,  -312,  -312,  -312,     9,  -312,  -312,    69,   -11,   340,
    -312,  -312,    20,     9,  -312,    69,    69,  -312,  -312,  1435,
    1261,   307,  -312,  -312,  -312,  -312,  -312,  -312,   179,   312,
     149,   164,   158,   193,     7,   188,   188,   188,   140,   295,
     295,  -312,  -312,  -312,  -312,  -312,  -312,   211,  -312,  -312,
     121,  -312,   244,  -312,  -312,   539,    69,    69,    20,   159,
    -312,  -312,   313,   921,   173,  -312,   310,   173,   309,   350,
    1261,    33,  1261,  1261,  1261,  1261,  1261,  1261,  1261,  1261,
    1261,  1261,   539,  1261,  1261,   317,   159,  -312,  -312,   921,
     921,  -312,   159,  -312,  -312,  -312,  -312,   316,  1198,  1261,
    -312,  1261,  -312,  -312,    20,   159,   159,   320,  -312,   858,
     362,   159,  -312,  1261,  -312,  -312,  -312,    33,   539,  -312,
    -312,  -312,  1261,  -312,   294,   304,   323,   286,   291,   285,
     308,   138,   188,   188,    20,  -312,  -312,   371,  -312,    20,
    -312,  -312,    20,  -312,  -312,  -312,  -312,    30,    20,    20,
     858,  -312,   324,  -312,   921,  -312,  -312,  1261,    20,    33,
    -312,  1261,   921,  1261,    38,   371,  -312,   -11,   329,  -312,
     330,   333,   334,  -312,  -312,  -312,   921,  1261,    33,  -312,
    -312,    11,   325,  -312,   371,  -312,  -312,   858,   858,   858,
    -312,    33,  -312,    20,  1261,   858,   858,   335,   338,   339,
     341,  1261,   921,    20,  -312,  -312,  -312,  -312,  -312,  -312,
      20,  -312,   921,   921,  -312,  -312
};

/* YYDEFACT[STATE-NUM] -- Default reduction number in state STATE-NUM.
   Performed when YYTABLE does not specify something else to do.  Zero
   means the default is an error.  */
static const yytype_int16 yydefact[] =
{
      36,   220,     0,   220,     0,     0,     0,     0,     0,   191,
     193,   192,     0,   259,    97,     0,   189,     0,   265,   266,
       0,     0,     0,     0,     0,     0,     0,     0,   264,   190,
     261,   267,   262,     0,    57,     0,     0,   263,     0,     0,
     206,     0,     0,     5,    19,    32,    33,    34,    37,     3,
      16,    31,    17,    18,    20,    21,    22,    23,    24,    25,
      26,    27,    28,    29,    30,     0,   101,   109,   115,   119,
     123,   127,   131,   135,   139,   143,   150,   152,   155,   159,
     169,   172,   174,   173,   176,   195,   196,   194,   260,   256,
     257,   258,   222,     0,   221,   223,     0,    45,    51,     0,
     191,   193,   192,   190,     0,   177,   160,   169,   193,     0,
     271,   270,     0,    14,     0,   103,     0,     0,     0,     0,
     175,   174,     0,    98,     0,     0,     0,     0,   162,     0,
     161,     0,     0,   163,   164,     0,   220,   227,   228,   229,
     220,   231,   232,   233,   234,     0,     0,   236,     0,   191,
     240,   193,   192,   241,   242,   259,    97,     0,   189,   247,
     265,   266,   249,   250,   251,   252,     0,     0,   190,   261,
     262,    39,     0,     0,   211,     0,   217,   225,   255,   165,
     166,   167,   168,   204,   198,     0,   207,     0,     0,     1,
       4,     2,    35,   269,     0,   268,    58,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,   170,   171,   108,   107,     0,     0,     0,
       0,     0,   181,     0,     0,   182,    75,     0,    41,     0,
      49,    52,    74,   226,   229,   230,   232,   233,   238,   239,
     237,   256,   258,   242,   243,   244,   245,   246,   247,   248,
     235,   249,   250,   251,   252,   253,   254,   224,   219,   218,
     208,     0,     0,     0,    14,    15,     0,    12,   100,     0,
      99,     0,   193,     0,    71,    63,   104,   105,   112,   117,
     121,   125,   129,   133,   137,   141,   147,   169,    79,    81,
      40,    80,   180,    76,     0,    91,    39,     0,     0,    92,
      93,    44,     0,     0,    78,     0,     0,    38,   209,     0,
       0,   206,   200,   205,   199,   202,   197,   102,   120,     0,
     124,   128,   132,   136,   140,   146,   145,   144,   151,   153,
     154,   156,   157,   158,   110,   111,   179,     0,   185,   187,
       0,   184,     0,    46,    53,     0,     0,     0,     0,     0,
     273,   272,     0,     0,     0,    47,    54,     0,    66,    47,
      97,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,    96,    94,     0,
       0,   214,    14,   215,   210,   212,   213,   207,     0,     0,
     178,     0,   186,   183,     0,    14,    14,     0,    13,    36,
      60,     0,    43,     0,    50,    55,    42,     0,     0,    72,
     275,   274,    97,   106,   169,   122,     0,   126,   130,   134,
     138,   142,   149,   148,     0,   113,   114,    85,    82,     0,
      62,    77,     0,   201,   203,   116,   188,     0,     0,     0,
      36,    11,     0,     6,     0,    48,    56,    97,     0,     0,
      64,     0,     0,     0,     0,    86,    87,     0,     0,    61,
       0,     0,     0,     7,    59,    67,     0,    97,     0,   118,
      69,     0,     0,    83,    85,    88,    95,    36,    36,    36,
       8,     0,    70,     0,    97,    36,    36,     0,     0,     0,
       0,    97,     0,     0,    89,    90,    84,   216,     9,    10,
       0,    73,     0,     0,    65,    68
};

/* YYPGOTO[NTERM-NUM].  */
static const yytype_int16 yypgoto[] =
{
    -312,  -312,  -312,  -312,  -312,     0,  -236,  -312,  -258,     4,
    -312,   -47,   -13,     2,   -16,  -312,  -312,  -312,    -3,    35,
     170,  -260,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,
    -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,  -312,
    -312,  -312,  -312,   -88,  -312,   -59,  -312,  -312,  -312,  -312,
      96,  -311,  -128,    -2,  -312,  -312,   318,  -115,  -299,  -312,
    -312,  -312,  -312,   203,    41,   206,    42,   209,    45,   207,
      55,   223,    58,   224,    59,   -73,   225,   133,   491,  -312,
      50,    -4,     6,  -312,   -60,  -312,  -312,  -312,  -312,   118,
     120,  -312,  -312,   124,   128,  -114,    13,    54,  -167,  -312,
      -7,  -312,  -312,   -82,    43,    99,  -300
};

/* YYDEFGOTO[NTERM-NUM].  */
static const yytype_int16 yydefgoto[] =
{
       0,    42,    43,   191,   441,   105,   442,   265,   266,    45,
      46,    47,    48,   443,    50,    51,   274,    52,    96,   354,
      97,   355,   230,   231,   404,   405,    53,    54,    55,    56,
     361,   468,   407,   481,   360,   449,    57,    58,    59,    60,
      61,    62,   428,   454,   455,   456,   474,    63,    64,   299,
     300,   122,   269,    65,   275,   276,   374,    66,   277,    67,
     278,    68,   279,    69,   280,    70,   281,    71,   282,    72,
     283,    73,   284,    74,   285,    75,    76,    77,    78,    79,
      80,    81,    82,    83,   222,   340,    84,    85,   185,   186,
     187,    86,   173,   174,   381,   175,    93,    98,   176,   177,
      95,    87,    88,   196,   113,   352,   412
};

/* YYTABLE[YYPACT[STATE-NUM]] -- What to do in state STATE-NUM.  If
   positive, shift that token.  If negative, reduce the rule whose
   number is the opposite.  If YYTABLE_NINF, syntax error.  */
static const yytype_int16 yytable[] =
{
      44,   192,    49,   302,   127,    44,   348,   118,   120,   109,
     350,   226,   123,   359,   228,   125,    99,   232,   121,   129,
     172,   350,   197,   225,   204,   116,   178,   205,   110,   110,
     110,   193,   119,    44,   410,   305,   290,   363,   306,   188,
     293,   126,   286,   295,   198,   110,   472,   301,    44,   409,
     114,   115,   336,   206,   107,    94,   341,    94,   124,   364,
     112,   292,   485,   413,   194,   416,   194,   131,   132,   262,
     110,   107,   315,   107,   425,   426,   107,   107,  -239,   317,
    -237,   351,   263,   319,   189,   107,   107,   195,   107,   107,
     411,   473,   351,   110,   110,  -245,   297,   178,   111,   111,
     111,   450,   334,   335,   446,   298,   339,   447,    89,   110,
      90,    91,   270,   172,   344,   111,    44,    44,   135,    44,
     288,   289,   294,   291,   432,   192,    44,   305,   306,   270,
     303,   325,   326,   327,    92,    44,   465,   438,   439,   304,
     111,   445,   178,    44,  -253,   178,   127,   109,   118,   467,
     120,   193,   469,    99,   123,   264,   483,   125,   370,  -254,
     121,   129,   190,   111,   111,   287,   194,   267,   484,   193,
     110,   183,    44,   493,   193,    89,   391,    90,    91,   111,
     500,   491,   311,   316,   371,    89,   184,    90,    91,   114,
      94,   115,   107,   392,    94,   386,   308,   312,   309,   112,
     124,    92,   208,   209,   462,   194,   372,   195,   200,   131,
     132,    92,   178,   107,   199,   107,   178,   394,   337,   202,
    -238,   219,   342,   227,   201,   195,   213,   214,   401,   215,
     195,   223,   216,   207,   178,   178,   220,   203,   221,   229,
     111,   488,   489,   490,   424,   373,   224,   107,   221,   107,
     107,   107,   107,   107,   107,   107,   107,   107,   107,   107,
     107,   107,   107,   313,   213,   214,   194,   215,   213,   214,
     216,   117,   402,   434,   435,   406,   436,   194,   314,   261,
     448,   390,   377,   217,    89,  -243,    90,    91,  -246,   286,
     286,   286,   286,   286,   286,   286,   286,   422,   423,   194,
     286,   286,   178,    89,   345,    90,    91,   357,   358,    89,
      92,    90,    91,  -248,   393,  -235,   346,   347,   267,   117,
    -219,    89,  -218,    90,    91,   356,   356,   356,   310,    92,
     286,   213,   214,   349,   215,    92,   362,   216,  -226,   365,
     376,   329,   330,   270,  -230,   366,   368,    92,   382,   382,
     373,   367,   369,    44,   298,   459,  -257,   400,   123,   210,
     211,   212,   183,   389,   401,   399,   403,   408,   353,   427,
     270,   313,   440,   444,   451,   453,   486,   463,   286,    44,
      44,   477,   478,   430,   431,   479,   487,   480,   496,   395,
     396,   497,   498,   375,   499,   378,   475,   343,   218,    44,
     318,   379,   380,   398,   415,   320,   270,   417,   322,   321,
     123,   418,   414,   107,   414,   107,   107,   107,   107,   107,
     107,   107,   419,   414,   414,   323,   420,   324,   421,   387,
     429,   388,   328,   385,   383,     0,   267,     0,     0,     0,
      44,   476,     0,     0,    44,   123,     0,   397,   464,   267,
     267,   471,    44,   414,     0,   356,   470,     0,     0,     0,
       0,     0,     0,     0,     0,   123,    44,     0,     0,     0,
     482,     0,     0,     0,     0,     0,     0,    44,    44,    44,
       0,     0,   123,     0,     0,    44,    44,   494,   495,   123,
       0,     0,    44,   437,     0,   106,   501,     0,     0,     0,
       0,   414,    44,    44,     0,     0,   504,   505,     0,     0,
       0,     0,   128,     0,   130,     0,     0,   133,   134,     0,
       0,     0,     0,   452,     0,     0,   179,   180,   457,   181,
     182,   458,     0,     0,     0,     0,     0,   460,   461,     0,
     268,     0,     0,     0,     0,     0,     0,   466,     4,     0,
       0,     6,     0,     0,     0,   100,     0,   101,   102,     0,
      12,    13,     0,     0,    16,     0,    18,    19,     0,    21,
       0,    23,     0,     0,     0,     0,    26,    27,     0,    28,
       0,   103,   492,     0,  -177,     0,    30,    31,    32,     0,
       0,   104,   502,     0,     0,     0,     0,     0,     0,   503,
    -177,    35,    36,  -177,    37,     0,    38,    39,    40,     0,
      41,     0,     0,     0,     0,     0,     0,     0,  -177,  -177,
       0,     0,     0,     0,     0,     0,  -177,  -177,  -177,  -177,
       0,     0,     0,   106,     0,     0,     0,  -177,  -177,  -177,
       0,  -177,  -177,  -177,  -177,     0,     0,  -177,     0,  -177,
       0,     0,     0,     0,   128,     0,   130,     0,     0,     0,
     136,   137,   138,   139,   140,   141,   142,   143,   144,   145,
     146,   147,   148,   149,   150,   151,   152,   153,   154,   155,
     156,   157,   158,   159,   160,   161,   162,   163,   164,   165,
     166,   167,     0,     0,    26,    27,     0,    28,     0,   168,
       0,   331,   332,   333,   169,    31,   170,     0,     0,    33,
     171,     0,     0,     0,    34,     0,     0,     0,     0,    35,
      36,     0,    37,     0,    38,    39,    40,     1,    41,     0,
       2,     3,     0,     4,     5,     0,     6,     7,     0,     8,
       9,     0,    10,    11,     0,    12,    13,    14,    15,    16,
      17,    18,    19,    20,    21,    22,    23,    24,    25,     0,
       0,    26,    27,     0,    28,     0,    29,     0,     0,     0,
       0,    30,    31,    32,     0,     0,    33,   296,     0,     0,
       0,    34,     0,     0,     0,     0,    35,    36,     0,    37,
       0,    38,    39,    40,     1,    41,     0,     2,     3,     0,
       4,     5,     0,     6,     7,     0,     8,     9,     0,    10,
      11,     0,    12,    13,    14,    15,    16,    17,    18,    19,
      20,    21,    22,    23,    24,    25,     0,     0,    26,    27,
       0,    28,     0,    29,     0,     0,     0,     0,    30,    31,
      32,     0,     0,    33,   307,     0,     0,     0,    34,     0,
       0,     0,     0,    35,    36,     0,    37,     0,    38,    39,
      40,     1,    41,     0,     2,     3,     0,     4,     5,     0,
       6,     7,     0,     8,     9,     0,    10,    11,     0,    12,
      13,    14,    15,    16,    17,    18,    19,    20,    21,    22,
      23,    24,    25,     0,     0,    26,    27,     0,    28,     0,
      29,     0,     0,     0,     0,    30,    31,    32,     0,     0,
      33,     0,     0,     0,     0,    34,     0,     0,     0,     0,
      35,    36,     0,    37,     1,    38,    39,    40,     3,    41,
       4,     5,     0,     6,     7,     0,     8,     9,     0,   108,
      11,     0,    12,    13,    14,    15,    16,    17,    18,    19,
      20,    21,    22,    23,    24,    25,     0,     0,    26,    27,
       0,    28,     0,    29,     0,     0,     0,     0,    30,    31,
      32,     0,     0,    33,     0,     0,     0,     0,    34,     0,
       0,     0,     0,    35,    36,     0,    37,     0,    38,    39,
      40,   271,    41,     0,     4,     0,     0,     6,     0,     0,
       0,   100,     0,   272,   102,     0,    12,    13,     0,     0,
      16,     0,    18,    19,     0,    21,   273,    23,     0,     0,
       0,     0,    26,    27,  -208,    28,     0,   103,     0,     0,
       0,     0,    30,    31,    32,     0,     0,   104,     0,     0,
    -208,     0,     0,  -208,     0,     0,     0,    35,    36,     0,
      37,     0,    38,    39,    40,     0,    41,     0,  -208,  -208,
       0,     0,     0,     0,     0,     0,  -208,  -208,  -208,  -208,
       0,     0,     0,     0,     0,     0,     0,  -208,  -208,  -208,
       0,  -208,  -208,  -208,  -208,     4,     0,  -208,     6,  -208,
       0,     0,   100,     0,   101,   102,     0,    12,    13,     0,
       0,    16,     0,    18,    19,     0,    21,     0,    23,     0,
       0,     0,     0,    26,    27,     0,    28,     0,   103,     0,
       0,     0,     0,    30,    31,    32,     0,     0,   104,     0,
       0,     0,     0,     0,     0,     0,     0,     0,    35,    36,
       0,    37,     0,    38,    39,    40,     4,    41,   338,     6,
       0,     0,     0,   100,     0,   101,   102,     0,    12,    13,
       0,     0,    16,     0,    18,    19,     0,    21,     0,    23,
       0,     0,     0,     0,    26,    27,     0,    28,     0,   103,
       0,     0,     0,     0,    30,    31,    32,     0,  -244,   104,
       0,     0,     0,     0,     0,     0,     0,     0,     0,    35,
      36,     0,    37,     0,    38,    39,    40,     4,    41,     0,
       6,     0,     0,     0,   100,     0,   101,   102,     0,    12,
      13,     0,     0,    16,     0,    18,    19,     0,    21,     0,
      23,     0,     0,     0,     0,    26,    27,     0,    28,     0,
     103,     0,     0,     0,     0,    30,    31,    32,     0,     0,
     104,     0,     0,     0,     0,     0,     0,     0,     0,     0,
      35,    36,     0,    37,     0,    38,    39,    40,   433,    41,
       4,     0,     0,     6,     0,     0,     0,   100,     0,   101,
     102,     0,    12,    13,     0,     0,    16,     0,    18,    19,
       0,    21,     0,    23,     0,     0,     0,     0,    26,    27,
       0,    28,     0,   103,     0,     0,     0,     0,    30,    31,
      32,     0,     0,   104,     0,     0,     0,     0,     0,     0,
       0,     0,     0,    35,    36,     0,    37,     6,    38,    39,
      40,   100,    41,   101,   102,     0,    12,    13,     0,     0,
      16,     0,    18,    19,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,    28,     0,   103,     0,     0,
       0,     0,    30,    31,    32,     0,     0,   104,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
      37,     0,     0,     0,    40,     0,    41,   233,   137,   138,
     234,   235,   141,   236,   237,   144,   238,   239,   147,   240,
     241,   150,    90,   242,   153,   243,   244,   245,   246,   247,
     248,   249,   250,   251,   252,   253,   254,   255,   256,     0,
       0,     0,     0,     0,     0,     0,   257,     0,     0,     0,
       0,   258,     0,   259,     0,     0,     0,   260,   233,   137,
     138,   234,   235,   141,   236,   237,   144,   238,   239,   147,
     240,   241,   150,    90,   242,   153,   243,   244,   245,   246,
     247,   248,   249,   250,   251,   252,   253,   254,   255,   256,
       0,     0,     0,     0,     0,     0,     0,   257,     0,     0,
       0,     0,   258,     0,   259,     0,     0,     0,   384,   233,
     137,   138,   234,   235,   141,   236,   237,   144,   238,   239,
     147,   240,    89,     0,    90,    91,     0,   243,   244,   245,
     246,   247,   248,   249,   250,   251,   252,   253,   254,   255,
     256,     0,     0,     0,     0,     0,     0,     0,   257,     0,
       0,     0,     0,   258,     0,   259,     0,  -256,   233,   137,
     138,   234,   235,   141,   236,   237,   144,   238,   239,   147,
     240,    89,     0,    90,    91,     0,   243,   244,   245,   246,
     247,   248,   249,   250,   251,   252,   253,   254,   255,   256,
       0,     0,     0,     0,     0,     0,     0,   257,     0,     0,
       0,     0,   258,     0,   259,     0,  -258,   233,   137,   138,
     234,   235,   141,   236,   237,   144,   238,   239,   147,   240,
      89,   150,    90,    91,   153,   243,   244,   245,   246,   247,
     248,   249,   250,   251,   252,   253,   254,   255,   256,     0,
       0,     0,     0,     0,     0,     0,   257,     0,     0,     0,
       0,   258,     0,   259,   233,   137,   138,   234,   235,   141,
     236,   237,   144,   238,   239,   147,   240,    89,   150,    90,
      91,   153,   243,   244,   245,   246,   247,   248,   249,   250,
     251,   252,   253,   254,   255,   256,     0,     0,     0,     0,
       0,     0,     0,   257
};

static const yytype_int16 yycheck[] =
{
       0,    48,     0,   131,    20,     5,   264,    10,    12,     5,
       1,    93,    14,   273,    96,    17,     3,    99,    12,    22,
      33,     1,    36,    83,    17,    51,    33,    20,     1,     1,
       1,     1,    51,    33,     1,   149,   118,    36,   152,    41,
     122,    52,   115,   125,    58,     1,     8,   129,    48,   360,
       7,     8,   219,    46,     4,     1,   223,     3,    15,    58,
       6,   121,    51,   362,    55,   364,    55,    24,    25,    41,
       1,    21,   187,    23,   373,   374,    26,    27,    51,   194,
      51,    72,    54,   198,     0,    35,    36,    57,    38,    39,
      57,    53,    72,     1,     1,    51,     5,   104,    71,    71,
      71,   412,   217,   218,   403,    14,   221,   407,    16,     1,
      18,    19,   114,   126,   229,    71,   116,   117,    51,   119,
     116,   117,   124,   119,   382,   172,   126,   241,   242,   131,
     132,   204,   205,   206,    42,   135,   447,   395,   396,   135,
      71,   401,   149,   143,    51,   152,   162,   143,   151,   449,
     154,     1,   451,   140,   156,   112,   467,   159,    20,    51,
     154,   164,    39,    71,    71,   115,    55,   113,   468,     1,
       1,    55,   172,   484,     1,    16,    55,    18,    19,    71,
     491,   481,    55,    72,    46,    16,    70,    18,    19,   146,
     136,   148,   142,    72,   140,   310,    53,    70,    55,   145,
     157,    42,    62,    63,   440,    55,    17,    57,    59,   166,
     167,    42,   219,   163,    35,   165,   223,   345,   220,    61,
      51,    54,   224,    55,    60,    57,    37,    38,    55,    40,
      57,    54,    43,    45,   241,   242,    69,    44,    71,    56,
      71,   477,   478,   479,   372,    56,    69,   197,    71,   199,
     200,   201,   202,   203,   204,   205,   206,   207,   208,   209,
     210,   211,   212,    55,    37,    38,    55,    40,    37,    38,
      43,    51,   354,   388,   389,   357,   391,    55,    70,    33,
     408,    70,   298,    56,    16,    51,    18,    19,    51,   362,
     363,   364,   365,   366,   367,   368,   369,   370,   371,    55,
     373,   374,   309,    16,   261,    18,    19,   272,   273,    16,
      42,    18,    19,    51,    70,    51,   262,   263,   264,    51,
      51,    16,    51,    18,    19,   271,   272,   273,    51,    42,
     403,    37,    38,    55,    40,    42,    55,    43,    51,    35,
     297,   208,   209,   345,    51,    59,    61,    42,   305,   306,
      56,    60,    44,   353,    14,   437,    51,   353,   360,    64,
      65,    66,    55,    51,    55,    52,    56,    17,   269,    52,
     372,    55,    52,    11,    51,     4,    51,    53,   451,   379,
     380,    52,    52,   379,   380,    52,   474,    53,    53,   346,
     347,    53,    53,   294,    53,   299,   455,   227,    80,   399,
     197,   302,   303,   349,   363,   199,   408,   365,   201,   200,
     412,   366,   362,   363,   364,   365,   366,   367,   368,   369,
     370,   371,   367,   373,   374,   202,   368,   203,   369,   311,
     376,   311,   207,   309,   306,    -1,   382,    -1,    -1,    -1,
     440,   457,    -1,    -1,   444,   447,    -1,   348,   444,   395,
     396,   453,   452,   403,    -1,   401,   452,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,   467,   466,    -1,    -1,    -1,
     466,    -1,    -1,    -1,    -1,    -1,    -1,   477,   478,   479,
      -1,    -1,   484,    -1,    -1,   485,   486,   485,   486,   491,
      -1,    -1,   492,   394,    -1,     4,   492,    -1,    -1,    -1,
      -1,   451,   502,   503,    -1,    -1,   502,   503,    -1,    -1,
      -1,    -1,    21,    -1,    23,    -1,    -1,    26,    27,    -1,
      -1,    -1,    -1,   424,    -1,    -1,    35,    36,   429,    38,
      39,   432,    -1,    -1,    -1,    -1,    -1,   438,   439,    -1,
       1,    -1,    -1,    -1,    -1,    -1,    -1,   448,     9,    -1,
      -1,    12,    -1,    -1,    -1,    16,    -1,    18,    19,    -1,
      21,    22,    -1,    -1,    25,    -1,    27,    28,    -1,    30,
      -1,    32,    -1,    -1,    -1,    -1,    37,    38,    -1,    40,
      -1,    42,   483,    -1,     1,    -1,    47,    48,    49,    -1,
      -1,    52,   493,    -1,    -1,    -1,    -1,    -1,    -1,   500,
      17,    62,    63,    20,    65,    -1,    67,    68,    69,    -1,
      71,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    35,    36,
      -1,    -1,    -1,    -1,    -1,    -1,    43,    44,    45,    46,
      -1,    -1,    -1,   142,    -1,    -1,    -1,    54,    55,    56,
      -1,    58,    59,    60,    61,    -1,    -1,    64,    -1,    66,
      -1,    -1,    -1,    -1,   163,    -1,   165,    -1,    -1,    -1,
       3,     4,     5,     6,     7,     8,     9,    10,    11,    12,
      13,    14,    15,    16,    17,    18,    19,    20,    21,    22,
      23,    24,    25,    26,    27,    28,    29,    30,    31,    32,
      33,    34,    -1,    -1,    37,    38,    -1,    40,    -1,    42,
      -1,   210,   211,   212,    47,    48,    49,    -1,    -1,    52,
      53,    -1,    -1,    -1,    57,    -1,    -1,    -1,    -1,    62,
      63,    -1,    65,    -1,    67,    68,    69,     3,    71,    -1,
       6,     7,    -1,     9,    10,    -1,    12,    13,    -1,    15,
      16,    -1,    18,    19,    -1,    21,    22,    23,    24,    25,
      26,    27,    28,    29,    30,    31,    32,    33,    34,    -1,
      -1,    37,    38,    -1,    40,    -1,    42,    -1,    -1,    -1,
      -1,    47,    48,    49,    -1,    -1,    52,    53,    -1,    -1,
      -1,    57,    -1,    -1,    -1,    -1,    62,    63,    -1,    65,
      -1,    67,    68,    69,     3,    71,    -1,     6,     7,    -1,
       9,    10,    -1,    12,    13,    -1,    15,    16,    -1,    18,
      19,    -1,    21,    22,    23,    24,    25,    26,    27,    28,
      29,    30,    31,    32,    33,    34,    -1,    -1,    37,    38,
      -1,    40,    -1,    42,    -1,    -1,    -1,    -1,    47,    48,
      49,    -1,    -1,    52,    53,    -1,    -1,    -1,    57,    -1,
      -1,    -1,    -1,    62,    63,    -1,    65,    -1,    67,    68,
      69,     3,    71,    -1,     6,     7,    -1,     9,    10,    -1,
      12,    13,    -1,    15,    16,    -1,    18,    19,    -1,    21,
      22,    23,    24,    25,    26,    27,    28,    29,    30,    31,
      32,    33,    34,    -1,    -1,    37,    38,    -1,    40,    -1,
      42,    -1,    -1,    -1,    -1,    47,    48,    49,    -1,    -1,
      52,    -1,    -1,    -1,    -1,    57,    -1,    -1,    -1,    -1,
      62,    63,    -1,    65,     3,    67,    68,    69,     7,    71,
       9,    10,    -1,    12,    13,    -1,    15,    16,    -1,    18,
      19,    -1,    21,    22,    23,    24,    25,    26,    27,    28,
      29,    30,    31,    32,    33,    34,    -1,    -1,    37,    38,
      -1,    40,    -1,    42,    -1,    -1,    -1,    -1,    47,    48,
      49,    -1,    -1,    52,    -1,    -1,    -1,    -1,    57,    -1,
      -1,    -1,    -1,    62,    63,    -1,    65,    -1,    67,    68,
      69,     6,    71,    -1,     9,    -1,    -1,    12,    -1,    -1,
      -1,    16,    -1,    18,    19,    -1,    21,    22,    -1,    -1,
      25,    -1,    27,    28,    -1,    30,    31,    32,    -1,    -1,
      -1,    -1,    37,    38,     1,    40,    -1,    42,    -1,    -1,
      -1,    -1,    47,    48,    49,    -1,    -1,    52,    -1,    -1,
      17,    -1,    -1,    20,    -1,    -1,    -1,    62,    63,    -1,
      65,    -1,    67,    68,    69,    -1,    71,    -1,    35,    36,
      -1,    -1,    -1,    -1,    -1,    -1,    43,    44,    45,    46,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    54,    55,    56,
      -1,    58,    59,    60,    61,     9,    -1,    64,    12,    66,
      -1,    -1,    16,    -1,    18,    19,    -1,    21,    22,    -1,
      -1,    25,    -1,    27,    28,    -1,    30,    -1,    32,    -1,
      -1,    -1,    -1,    37,    38,    -1,    40,    -1,    42,    -1,
      -1,    -1,    -1,    47,    48,    49,    -1,    -1,    52,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    62,    63,
      -1,    65,    -1,    67,    68,    69,     9,    71,    72,    12,
      -1,    -1,    -1,    16,    -1,    18,    19,    -1,    21,    22,
      -1,    -1,    25,    -1,    27,    28,    -1,    30,    -1,    32,
      -1,    -1,    -1,    -1,    37,    38,    -1,    40,    -1,    42,
      -1,    -1,    -1,    -1,    47,    48,    49,    -1,    51,    52,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    62,
      63,    -1,    65,    -1,    67,    68,    69,     9,    71,    -1,
      12,    -1,    -1,    -1,    16,    -1,    18,    19,    -1,    21,
      22,    -1,    -1,    25,    -1,    27,    28,    -1,    30,    -1,
      32,    -1,    -1,    -1,    -1,    37,    38,    -1,    40,    -1,
      42,    -1,    -1,    -1,    -1,    47,    48,    49,    -1,    -1,
      52,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      62,    63,    -1,    65,    -1,    67,    68,    69,    70,    71,
       9,    -1,    -1,    12,    -1,    -1,    -1,    16,    -1,    18,
      19,    -1,    21,    22,    -1,    -1,    25,    -1,    27,    28,
      -1,    30,    -1,    32,    -1,    -1,    -1,    -1,    37,    38,
      -1,    40,    -1,    42,    -1,    -1,    -1,    -1,    47,    48,
      49,    -1,    -1,    52,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    62,    63,    -1,    65,    12,    67,    68,
      69,    16,    71,    18,    19,    -1,    21,    22,    -1,    -1,
      25,    -1,    27,    28,    -1,    -1,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    40,    -1,    42,    -1,    -1,
      -1,    -1,    47,    48,    49,    -1,    -1,    52,    -1,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      65,    -1,    -1,    -1,    69,    -1,    71,     3,     4,     5,
       6,     7,     8,     9,    10,    11,    12,    13,    14,    15,
      16,    17,    18,    19,    20,    21,    22,    23,    24,    25,
      26,    27,    28,    29,    30,    31,    32,    33,    34,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    42,    -1,    -1,    -1,
      -1,    47,    -1,    49,    -1,    -1,    -1,    53,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    17,    18,    19,    20,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    42,    -1,    -1,
      -1,    -1,    47,    -1,    49,    -1,    -1,    -1,    53,     3,
       4,     5,     6,     7,     8,     9,    10,    11,    12,    13,
      14,    15,    16,    -1,    18,    19,    -1,    21,    22,    23,
      24,    25,    26,    27,    28,    29,    30,    31,    32,    33,
      34,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    42,    -1,
      -1,    -1,    -1,    47,    -1,    49,    -1,    51,     3,     4,
       5,     6,     7,     8,     9,    10,    11,    12,    13,    14,
      15,    16,    -1,    18,    19,    -1,    21,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    32,    33,    34,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    42,    -1,    -1,
      -1,    -1,    47,    -1,    49,    -1,    51,     3,     4,     5,
       6,     7,     8,     9,    10,    11,    12,    13,    14,    15,
      16,    17,    18,    19,    20,    21,    22,    23,    24,    25,
      26,    27,    28,    29,    30,    31,    32,    33,    34,    -1,
      -1,    -1,    -1,    -1,    -1,    -1,    42,    -1,    -1,    -1,
      -1,    47,    -1,    49,     3,     4,     5,     6,     7,     8,
       9,    10,    11,    12,    13,    14,    15,    16,    17,    18,
      19,    20,    21,    22,    23,    24,    25,    26,    27,    28,
      29,    30,    31,    32,    33,    34,    -1,    -1,    -1,    -1,
      -1,    -1,    -1,    42
};

/* YYSTOS[STATE-NUM] -- The symbol kind of the accessing symbol of
   state STATE-NUM.  */
static const yytype_uint8 yystos[] =
{
       0,     3,     6,     7,     9,    10,    12,    13,    15,    16,
      18,    19,    21,    22,    23,    24,    25,    26,    27,    28,
      29,    30,    31,    32,    33,    34,    37,    38,    40,    42,
      47,    48,    49,    52,    57,    62,    63,    65,    67,    68,
      69,    71,    74,    75,    78,    82,    83,    84,    85,    86,
      87,    88,    90,    99,   100,   101,   102,   109,   110,   111,
     112,   113,   114,   120,   121,   126,   130,   132,   134,   136,
     138,   140,   142,   144,   146,   148,   149,   150,   151,   152,
     153,   154,   155,   156,   159,   160,   164,   174,   175,    16,
      18,    19,    42,   169,   170,   173,    91,    93,   170,   169,
      16,    18,    19,    42,    52,    78,   151,   153,    18,    82,
       1,    71,   170,   177,   177,   177,    51,    51,    91,    51,
     154,   155,   124,   126,   177,   126,    52,    87,   151,    91,
     151,   177,   177,   151,   151,    51,     3,     4,     5,     6,
       7,     8,     9,    10,    11,    12,    13,    14,    15,    16,
      17,    18,    19,    20,    21,    22,    23,    24,    25,    26,
      27,    28,    29,    30,    31,    32,    33,    34,    42,    47,
      49,    53,    85,   165,   166,   168,   171,   172,   173,   151,
     151,   151,   151,    55,    70,   161,   162,   163,   126,     0,
      39,    76,    84,     1,    55,    57,   176,    36,    58,    35,
      59,    60,    61,    44,    17,    20,    46,    45,    62,    63,
      64,    65,    66,    37,    38,    40,    43,    56,   129,    54,
      69,    71,   157,    54,    69,   157,   176,    55,   176,    56,
      95,    96,   176,     3,     6,     7,     9,    10,    12,    13,
      15,    16,    19,    21,    22,    23,    24,    25,    26,    27,
      28,    29,    30,    31,    32,    33,    34,    42,    47,    49,
      53,    33,    41,    54,   177,    80,    81,   170,     1,   125,
     126,     6,    18,    31,    89,   127,   128,   131,   133,   135,
     137,   139,   141,   143,   145,   147,   148,   153,    82,    82,
     176,    82,   157,   176,   126,   176,    53,     5,    14,   122,
     123,   176,   125,   126,    82,   168,   168,    53,    53,    55,
      51,    55,    70,    55,    70,   130,    72,   130,   136,   130,
     138,   140,   142,   144,   146,   148,   148,   148,   149,   150,
     150,   151,   151,   151,   130,   130,   171,   126,    72,   130,
     158,   171,   126,    93,   130,   177,   170,   170,    81,    55,
       1,    72,   178,   178,    92,    94,   170,    92,    92,    94,
     107,   103,    55,    36,    58,    35,    59,    60,    61,    44,
      20,    46,    17,    56,   129,   178,   177,    87,   123,   178,
     178,   167,   177,   167,    53,   166,   130,   162,   163,    51,
      70,    55,    72,    70,   125,   177,   177,   178,   170,    52,
      82,    55,   176,    56,    97,    98,   176,   105,    17,   124,
       1,    57,   179,   131,   153,   137,   131,   139,   141,   143,
     145,   147,   148,   148,   125,   131,   131,    52,   115,   170,
      82,    82,    81,    70,   130,   130,   130,   178,    81,    81,
      52,    77,    79,    86,    11,    94,   131,   179,   125,   108,
     124,    51,   178,     4,   116,   117,   118,   178,   178,   176,
     178,   178,    79,    53,    82,   124,   178,   179,   104,   131,
      82,   126,     8,    53,   119,   118,    87,    52,    52,    52,
      53,   106,    82,   124,   179,    51,    51,   116,    79,    79,
      79,   179,   178,   124,    86,    86,    53,    53,    53,    53,
     124,    82,   178,   178,    82,    82
};

/* YYR1[RULE-NUM] -- Symbol kind of the left-hand side of rule RULE-NUM.  */
static const yytype_uint8 yyr1[] =
{
       0,    73,    74,    75,    76,    76,    77,    78,    78,    78,
      78,    79,    80,    80,    81,    81,    82,    82,    82,    82,
      82,    82,    82,    82,    82,    82,    82,    82,    82,    82,
      82,    83,    84,    84,    85,    85,    86,    86,    87,    87,
      88,    88,    89,    89,    90,    91,    91,    92,    92,    93,
      94,    95,    95,    96,    97,    97,    98,    99,   100,   101,
     101,   102,   102,   103,   104,   102,   105,   106,   102,   102,
     102,   107,   108,   102,   109,   110,   111,   112,   113,   113,
     113,   113,   114,   115,   115,   116,   116,   117,   117,   118,
     119,   120,   121,   121,   121,   122,   123,   124,   124,   125,
     125,   126,   126,   127,   127,   128,   128,   129,   129,   130,
     130,   130,   131,   131,   131,   132,   132,   133,   133,   134,
     134,   135,   135,   136,   136,   137,   137,   138,   138,   139,
     139,   140,   140,   141,   141,   142,   142,   143,   143,   144,
     144,   145,   145,   146,   146,   146,   146,   147,   147,   147,
     148,   148,   149,   149,   149,   150,   150,   150,   150,   151,
     151,   151,   151,   151,   151,   151,   151,   151,   151,   152,
     152,   152,   153,   153,   154,   154,   155,   155,   155,   155,
     155,   156,   156,   156,   156,   157,   157,   158,   158,   159,
     159,   159,   159,   159,   159,   159,   159,   159,   160,   160,
     160,   160,   161,   161,   162,   162,   163,   163,   164,   164,
     164,   165,   165,   166,   166,   166,   167,   168,   168,   168,
     169,   169,   170,   170,   171,   171,   172,   172,   172,   172,
     172,   172,   172,   172,   172,   172,   172,   172,   172,   172,
     172,   172,   172,   172,   172,   172,   172,   172,   172,   172,
     172,   172,   172,   172,   172,   172,   173,   173,   173,   174,
     174,   174,   174,   174,   174,   175,   175,   175,   176,   176,
     177,   177,   178,   178,   179,   179
};

/* YYR2[RULE-NUM] -- Number of symbols on the right-hand side of rule RULE-NUM.  */
static const yytype_int8 yyr2[] =
{
       0,     2,     2,     1,     1,     0,     1,     7,     8,    10,
      10,     1,     1,     3,     0,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     2,     0,     1,     3,     2,
       3,     3,     3,     3,     3,     1,     3,     1,     3,     2,
       2,     0,     1,     2,     0,     1,     2,     1,     2,     7,
       5,     7,     5,     0,     0,    11,     0,     0,    12,     7,
       8,     0,     0,    10,     3,     3,     3,     5,     3,     3,
       3,     3,     5,     3,     5,     0,     1,     1,     2,     4,
       3,     3,     3,     3,     4,     5,     2,     0,     1,     1,
       1,     1,     3,     0,     1,     1,     3,     1,     1,     1,
       3,     3,     1,     3,     3,     1,     5,     1,     5,     1,
       3,     1,     3,     1,     3,     1,     3,     1,     3,     1,
       3,     1,     3,     1,     3,     1,     3,     1,     3,     1,
       3,     1,     3,     1,     3,     3,     3,     1,     3,     3,
       1,     3,     1,     3,     3,     1,     3,     3,     3,     1,
       2,     2,     2,     2,     2,     2,     2,     2,     2,     1,
       2,     2,     1,     1,     1,     2,     1,     1,     4,     3,
       3,     2,     2,     4,     3,     2,     3,     1,     3,     1,
       1,     1,     1,     1,     1,     1,     1,     3,     2,     3,
       3,     5,     2,     4,     1,     2,     0,     1,     2,     3,
       4,     1,     3,     3,     3,     3,     6,     1,     1,     1,
       0,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1
};


enum { YYENOMEM = -2 };

#define yyerrok         (yyerrstatus = 0)
#define yyclearin       (yychar = PARSER_EMPTY)

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYNOMEM         goto yyexhaustedlab


#define YYRECOVERING()  (!!yyerrstatus)

#define YYBACKUP(Token, Value)                                    \
  do                                                              \
    if (yychar == PARSER_EMPTY)                                        \
      {                                                           \
        yychar = (Token);                                         \
        yylval = (Value);                                         \
        YYPOPSTACK (yylen);                                       \
        yystate = *yyssp;                                         \
        goto yybackup;                                            \
      }                                                           \
    else                                                          \
      {                                                           \
        yyerror (&yylloc, ctx, YY_("syntax error: cannot back up")); \
        YYERROR;                                                  \
      }                                                           \
  while (0)

/* Backward compatibility with an undocumented macro.
   Use PARSER_error or PARSER_UNDEF. */
#define YYERRCODE PARSER_UNDEF

/* YYLLOC_DEFAULT -- Set CURRENT to span from RHS[1] to RHS[N].
   If N is 0, then set CURRENT to the empty location which ends
   the previous symbol: RHS[0] (always defined).  */

#ifndef YYLLOC_DEFAULT
# define YYLLOC_DEFAULT(Current, Rhs, N)                                \
    do                                                                  \
      if (N)                                                            \
        {                                                               \
          (Current).first_line   = YYRHSLOC (Rhs, 1).first_line;        \
          (Current).first_column = YYRHSLOC (Rhs, 1).first_column;      \
          (Current).last_line    = YYRHSLOC (Rhs, N).last_line;         \
          (Current).last_column  = YYRHSLOC (Rhs, N).last_column;       \
        }                                                               \
      else                                                              \
        {                                                               \
          (Current).first_line   = (Current).last_line   =              \
            YYRHSLOC (Rhs, 0).last_line;                                \
          (Current).first_column = (Current).last_column =              \
            YYRHSLOC (Rhs, 0).last_column;                              \
        }                                                               \
    while (0)
#endif

#define YYRHSLOC(Rhs, K) ((Rhs)[K])


/* Enable debugging if requested.  */
#if PARSER_DEBUG

# ifndef YYFPRINTF
#  include <stdio.h> /* INFRINGES ON USER NAME SPACE */
#  define YYFPRINTF fprintf
# endif

# define YYDPRINTF(Args)                        \
do {                                            \
  if (yydebug)                                  \
    YYFPRINTF Args;                             \
} while (0)


/* YYLOCATION_PRINT -- Print the location on the stream.
   This macro was not mandated originally: define only if we know
   we won't break user code: when these are the locations we know.  */

# ifndef YYLOCATION_PRINT

#  if defined YY_LOCATION_PRINT

   /* Temporary convenience wrapper in case some people defined the
      undocumented and private YY_LOCATION_PRINT macros.  */
#   define YYLOCATION_PRINT(File, Loc)  YY_LOCATION_PRINT(File, *(Loc))

#  elif defined PARSER_LTYPE_IS_TRIVIAL && PARSER_LTYPE_IS_TRIVIAL

/* Print *YYLOCP on YYO.  Private, do not rely on its existence. */

YY_ATTRIBUTE_UNUSED
static int
yy_location_print_ (FILE *yyo, YYLTYPE const * const yylocp)
{
  int res = 0;
  int end_col = 0 != yylocp->last_column ? yylocp->last_column - 1 : 0;
  if (0 <= yylocp->first_line)
    {
      res += YYFPRINTF (yyo, "%d", yylocp->first_line);
      if (0 <= yylocp->first_column)
        res += YYFPRINTF (yyo, ".%d", yylocp->first_column);
    }
  if (0 <= yylocp->last_line)
    {
      if (yylocp->first_line < yylocp->last_line)
        {
          res += YYFPRINTF (yyo, "-%d", yylocp->last_line);
          if (0 <= end_col)
            res += YYFPRINTF (yyo, ".%d", end_col);
        }
      else if (0 <= end_col && yylocp->first_column < end_col)
        res += YYFPRINTF (yyo, "-%d", end_col);
    }
  return res;
}

#   define YYLOCATION_PRINT  yy_location_print_

    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT(File, Loc)  YYLOCATION_PRINT(File, &(Loc))

#  else

#   define YYLOCATION_PRINT(File, Loc) ((void) 0)
    /* Temporary convenience wrapper in case some people defined the
       undocumented and private YY_LOCATION_PRINT macros.  */
#   define YY_LOCATION_PRINT  YYLOCATION_PRINT

#  endif
# endif /* !defined YYLOCATION_PRINT */


# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)                    \
do {                                                                      \
  if (yydebug)                                                            \
    {                                                                     \
      YYFPRINTF (stderr, "%s ", Title);                                   \
      yy_symbol_print (stderr,                                            \
                  Kind, Value, Location, ctx); \
      YYFPRINTF (stderr, "\n");                                           \
    }                                                                     \
} while (0)


/*-----------------------------------.
| Print this symbol's value on YYO.  |
`-----------------------------------*/

static void
yy_symbol_value_print (FILE *yyo,
                       yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp, parser_ctx_t *ctx)
{
  FILE *yyoutput = yyo;
  YY_USE (yyoutput);
  YY_USE (yylocationp);
  YY_USE (ctx);
  if (!yyvaluep)
    return;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}


/*---------------------------.
| Print this symbol on YYO.  |
`---------------------------*/

static void
yy_symbol_print (FILE *yyo,
                 yysymbol_kind_t yykind, YYSTYPE const * const yyvaluep, YYLTYPE const * const yylocationp, parser_ctx_t *ctx)
{
  YYFPRINTF (yyo, "%s %s (",
             yykind < YYNTOKENS ? "token" : "nterm", yysymbol_name (yykind));

  YYLOCATION_PRINT (yyo, yylocationp);
  YYFPRINTF (yyo, ": ");
  yy_symbol_value_print (yyo, yykind, yyvaluep, yylocationp, ctx);
  YYFPRINTF (yyo, ")");
}

/*------------------------------------------------------------------.
| yy_stack_print -- Print the state stack from its BOTTOM up to its |
| TOP (included).                                                   |
`------------------------------------------------------------------*/

static void
yy_stack_print (yy_state_t *yybottom, yy_state_t *yytop)
{
  YYFPRINTF (stderr, "Stack now");
  for (; yybottom <= yytop; yybottom++)
    {
      int yybot = *yybottom;
      YYFPRINTF (stderr, " %d", yybot);
    }
  YYFPRINTF (stderr, "\n");
}

# define YY_STACK_PRINT(Bottom, Top)                            \
do {                                                            \
  if (yydebug)                                                  \
    yy_stack_print ((Bottom), (Top));                           \
} while (0)


/*------------------------------------------------.
| Report that the YYRULE is going to be reduced.  |
`------------------------------------------------*/

static void
yy_reduce_print (yy_state_t *yyssp, YYSTYPE *yyvsp, YYLTYPE *yylsp,
                 int yyrule, parser_ctx_t *ctx)
{
  int yylno = yyrline[yyrule];
  int yynrhs = yyr2[yyrule];
  int yyi;
  YYFPRINTF (stderr, "Reducing stack by rule %d (line %d):\n",
             yyrule - 1, yylno);
  /* The symbols being reduced.  */
  for (yyi = 0; yyi < yynrhs; yyi++)
    {
      YYFPRINTF (stderr, "   $%d = ", yyi + 1);
      yy_symbol_print (stderr,
                       YY_ACCESSING_SYMBOL (+yyssp[yyi + 1 - yynrhs]),
                       &yyvsp[(yyi + 1) - (yynrhs)],
                       &(yylsp[(yyi + 1) - (yynrhs)]), ctx);
      YYFPRINTF (stderr, "\n");
    }
}

# define YY_REDUCE_PRINT(Rule)          \
do {                                    \
  if (yydebug)                          \
    yy_reduce_print (yyssp, yyvsp, yylsp, Rule, ctx); \
} while (0)

/* Nonzero means print parse trace.  It is left uninitialized so that
   multiple parsers can coexist.  */
int yydebug;
#else /* !PARSER_DEBUG */
# define YYDPRINTF(Args) ((void) 0)
# define YY_SYMBOL_PRINT(Title, Kind, Value, Location)
# define YY_STACK_PRINT(Bottom, Top)
# define YY_REDUCE_PRINT(Rule)
#endif /* !PARSER_DEBUG */


/* YYINITDEPTH -- initial size of the parser's stacks.  */
#ifndef YYINITDEPTH
# define YYINITDEPTH 200
#endif

/* YYMAXDEPTH -- maximum size the stacks can grow to (effective only
   if the built-in stack extension method is used).

   Do not make this value too large; the results are undefined if
   YYSTACK_ALLOC_MAXIMUM < YYSTACK_BYTES (YYMAXDEPTH)
   evaluated with infinite-precision integer arithmetic.  */

#ifndef YYMAXDEPTH
# define YYMAXDEPTH 10000
#endif






/*-----------------------------------------------.
| Release the memory associated to this symbol.  |
`-----------------------------------------------*/

static void
yydestruct (const char *yymsg,
            yysymbol_kind_t yykind, YYSTYPE *yyvaluep, YYLTYPE *yylocationp, parser_ctx_t *ctx)
{
  YY_USE (yyvaluep);
  YY_USE (yylocationp);
  YY_USE (ctx);
  if (!yymsg)
    yymsg = "Deleting";
  YY_SYMBOL_PRINT (yymsg, yykind, yyvaluep, yylocationp);

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  YY_USE (yykind);
  YY_IGNORE_MAYBE_UNINITIALIZED_END
}






/*----------.
| yyparse.  |
`----------*/

int
yyparse (parser_ctx_t *ctx)
{
/* Lookahead token kind.  */
int yychar;


/* The semantic value of the lookahead symbol.  */
/* Default value used for initialization, for pacifying older GCCs
   or non-GCC compilers.  */
YY_INITIAL_VALUE (static YYSTYPE yyval_default;)
YYSTYPE yylval YY_INITIAL_VALUE (= yyval_default);

/* Location data for the lookahead symbol.  */
static YYLTYPE yyloc_default
# if defined PARSER_LTYPE_IS_TRIVIAL && PARSER_LTYPE_IS_TRIVIAL
  = { 1, 1, 1, 1 }
# endif
;
YYLTYPE yylloc = yyloc_default;

    /* Number of syntax errors so far.  */
    int yynerrs = 0;

    yy_state_fast_t yystate = 0;
    /* Number of tokens to shift before error messages enabled.  */
    int yyerrstatus = 0;

    /* Refer to the stacks through separate pointers, to allow yyoverflow
       to reallocate them elsewhere.  */

    /* Their size.  */
    YYPTRDIFF_T yystacksize = YYINITDEPTH;

    /* The state stack: array, bottom, top.  */
    yy_state_t yyssa[YYINITDEPTH];
    yy_state_t *yyss = yyssa;
    yy_state_t *yyssp = yyss;

    /* The semantic value stack: array, bottom, top.  */
    YYSTYPE yyvsa[YYINITDEPTH];
    YYSTYPE *yyvs = yyvsa;
    YYSTYPE *yyvsp = yyvs;

    /* The location stack: array, bottom, top.  */
    YYLTYPE yylsa[YYINITDEPTH];
    YYLTYPE *yyls = yylsa;
    YYLTYPE *yylsp = yyls;

  int yyn;
  /* The return value of yyparse.  */
  int yyresult;
  /* Lookahead symbol kind.  */
  yysymbol_kind_t yytoken = YYSYMBOL_YYEMPTY;
  /* The variables used to return semantic value and location from the
     action routines.  */
  YYSTYPE yyval;
  YYLTYPE yyloc;

  /* The locations where the error started and ended.  */
  YYLTYPE yyerror_range[3];



#define YYPOPSTACK(N)   (yyvsp -= (N), yyssp -= (N), yylsp -= (N))

  /* The number of symbols on the RHS of the reduced rule.
     Keep to zero when no symbol should be popped.  */
  int yylen = 0;

  YYDPRINTF ((stderr, "Starting parse\n"));

  yychar = PARSER_EMPTY; /* Cause a token to be read.  */

  yylsp[0] = yylloc;
  goto yysetstate;


/*------------------------------------------------------------.
| yynewstate -- push a new state, which is found in yystate.  |
`------------------------------------------------------------*/
yynewstate:
  /* In all cases, when you get here, the value and location stacks
     have just been pushed.  So pushing a state here evens the stacks.  */
  yyssp++;


/*--------------------------------------------------------------------.
| yysetstate -- set current state (the top of the stack) to yystate.  |
`--------------------------------------------------------------------*/
yysetstate:
  YYDPRINTF ((stderr, "Entering state %d\n", yystate));
  YY_ASSERT (0 <= yystate && yystate < YYNSTATES);
  YY_IGNORE_USELESS_CAST_BEGIN
  *yyssp = YY_CAST (yy_state_t, yystate);
  YY_IGNORE_USELESS_CAST_END
  YY_STACK_PRINT (yyss, yyssp);

  if (yyss + yystacksize - 1 <= yyssp)
#if !defined yyoverflow && !defined YYSTACK_RELOCATE
    YYNOMEM;
#else
    {
      /* Get the current used size of the three stacks, in elements.  */
      YYPTRDIFF_T yysize = yyssp - yyss + 1;

# if defined yyoverflow
      {
        /* Give user a chance to reallocate the stack.  Use copies of
           these so that the &'s don't force the real ones into
           memory.  */
        yy_state_t *yyss1 = yyss;
        YYSTYPE *yyvs1 = yyvs;
        YYLTYPE *yyls1 = yyls;

        /* Each stack pointer address is followed by the size of the
           data in use in that stack, in bytes.  This used to be a
           conditional around just the two extra args, but that might
           be undefined if yyoverflow is a macro.  */
        yyoverflow (YY_("memory exhausted"),
                    &yyss1, yysize * YYSIZEOF (*yyssp),
                    &yyvs1, yysize * YYSIZEOF (*yyvsp),
                    &yyls1, yysize * YYSIZEOF (*yylsp),
                    &yystacksize);
        yyss = yyss1;
        yyvs = yyvs1;
        yyls = yyls1;
      }
# else /* defined YYSTACK_RELOCATE */
      /* Extend the stack our own way.  */
      if (YYMAXDEPTH <= yystacksize)
        YYNOMEM;
      yystacksize *= 2;
      if (YYMAXDEPTH < yystacksize)
        yystacksize = YYMAXDEPTH;

      {
        yy_state_t *yyss1 = yyss;
        union yyalloc *yyptr =
          YY_CAST (union yyalloc *,
                   YYSTACK_ALLOC (YY_CAST (YYSIZE_T, YYSTACK_BYTES (yystacksize))));
        if (! yyptr)
          YYNOMEM;
        YYSTACK_RELOCATE (yyss_alloc, yyss);
        YYSTACK_RELOCATE (yyvs_alloc, yyvs);
        YYSTACK_RELOCATE (yyls_alloc, yyls);
#  undef YYSTACK_RELOCATE
        if (yyss1 != yyssa)
          YYSTACK_FREE (yyss1);
      }
# endif

      yyssp = yyss + yysize - 1;
      yyvsp = yyvs + yysize - 1;
      yylsp = yyls + yysize - 1;

      YY_IGNORE_USELESS_CAST_BEGIN
      YYDPRINTF ((stderr, "Stack size increased to %ld\n",
                  YY_CAST (long, yystacksize)));
      YY_IGNORE_USELESS_CAST_END

      if (yyss + yystacksize - 1 <= yyssp)
        YYABORT;
    }
#endif /* !defined yyoverflow && !defined YYSTACK_RELOCATE */


  if (yystate == YYFINAL)
    YYACCEPT;

  goto yybackup;


/*-----------.
| yybackup.  |
`-----------*/
yybackup:
  /* Do appropriate processing given the current state.  Read a
     lookahead token if we need one and don't already have one.  */

  /* First try to decide what to do without reference to lookahead token.  */
  yyn = yypact[yystate];
  if (yypact_value_is_default (yyn))
    goto yydefault;

  /* Not known => get a lookahead token if don't already have one.  */

  /* YYCHAR is either empty, or end-of-input, or a valid lookahead.  */
  if (yychar == PARSER_EMPTY)
    {
      YYDPRINTF ((stderr, "Reading a token\n"));
      yychar = yylex (&yylval, &yylloc, ctx);
    }

  if (yychar <= PARSER_EOF)
    {
      yychar = PARSER_EOF;
      yytoken = YYSYMBOL_YYEOF;
      YYDPRINTF ((stderr, "Now at end of input.\n"));
    }
  else if (yychar == PARSER_error)
    {
      /* The scanner already issued an error message, process directly
         to error recovery.  But do not keep the error token as
         lookahead, it is too special and may lead us to an endless
         loop in error recovery. */
      yychar = PARSER_UNDEF;
      yytoken = YYSYMBOL_YYerror;
      yyerror_range[1] = yylloc;
      goto yyerrlab1;
    }
  else
    {
      yytoken = YYTRANSLATE (yychar);
      YY_SYMBOL_PRINT ("Next token is", yytoken, &yylval, &yylloc);
    }

  /* If the proper action on seeing token YYTOKEN is to reduce or to
     detect an error, take that action.  */
  yyn += yytoken;
  if (yyn < 0 || YYLAST < yyn || yycheck[yyn] != yytoken)
    goto yydefault;
  yyn = yytable[yyn];
  if (yyn <= 0)
    {
      if (yytable_value_is_error (yyn))
        goto yyerrlab;
      yyn = -yyn;
      goto yyreduce;
    }

  /* Count tokens shifted since error; after three, turn off error
     status.  */
  if (yyerrstatus)
    yyerrstatus--;

  /* Shift the lookahead token.  */
  YY_SYMBOL_PRINT ("Shifting", yytoken, &yylval, &yylloc);
  yystate = yyn;
  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END
  *++yylsp = yylloc;

  /* Discard the shifted token.  */
  yychar = PARSER_EMPTY;
  goto yynewstate;


/*-----------------------------------------------------------.
| yydefault -- do the default action for the current state.  |
`-----------------------------------------------------------*/
yydefault:
  yyn = yydefact[yystate];
  if (yyn == 0)
    goto yyerrlab;
  goto yyreduce;


/*-----------------------------.
| yyreduce -- do a reduction.  |
`-----------------------------*/
yyreduce:
  /* yyn is the number of a rule to reduce with.  */
  yylen = yyr2[yyn];

  /* If YYLEN is nonzero, implement the default value of the action:
     '$$ = $1'.

     Otherwise, the following line sets YYVAL to garbage.
     This behavior is undocumented and Bison
     users should not rely upon it.  Assigning to YYVAL
     unconditionally makes the parser a bit smaller, and it avoids a
     GCC warning that YYVAL may be used uninitialized.  */
  yyval = yyvsp[1-yylen];

  /* Default location. */
  YYLLOC_DEFAULT (yyloc, (yylsp - yylen), yylen);
  yyerror_range[1] = yyloc;
  YY_REDUCE_PRINT (yyn);
  switch (yyn)
    {
  case 2: /* Script: ScriptBody HtmlComment  */
#line 254 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { ctx->source = (yyvsp[-1].statement_list) ? (yyvsp[-1].statement_list)->head : NULL;
                                  (void)parser_nerrs; /* avoid unused variable warning */ }
#line 2105 "parser.tab.c"
    break;

  case 3: /* ScriptBody: StatementList_opt  */
#line 259 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement_list) = (yyvsp[0].statement_list); }
#line 2111 "parser.tab.c"
    break;

  case 6: /* FunctionStatementList: StatementList_opt  */
#line 267 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement_list) = (yyvsp[0].statement_list); }
#line 2117 "parser.tab.c"
    break;

  case 7: /* FunctionExpression: kFUNCTION left_bracket FormalParameterList_opt right_bracket '{' FunctionBody '}'  */
#line 272 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_function_expression(ctx, NULL, (yyvsp[-4].parameter_list), (yyvsp[-1].statement_list), NULL, ctx->begin + (yylsp[-6]), (yylsp[0]) - (yylsp[-6]) + 1); }
#line 2123 "parser.tab.c"
    break;

  case 8: /* FunctionExpression: kFUNCTION Identifier left_bracket FormalParameterList_opt right_bracket '{' FunctionBody '}'  */
#line 274 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_function_expression(ctx, (yyvsp[-6].identifier), (yyvsp[-4].parameter_list), (yyvsp[-1].statement_list), NULL, ctx->begin + (yylsp[-7]), (yylsp[0]) - (yylsp[-7]) + 1); }
#line 2129 "parser.tab.c"
    break;

  case 9: /* FunctionExpression: kFUNCTION Identifier kDCOL Identifier left_bracket FormalParameterList_opt right_bracket '{' FunctionBody '}'  */
#line 276 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_function_expression(ctx, (yyvsp[-6].identifier), (yyvsp[-4].parameter_list), (yyvsp[-1].statement_list), (yyvsp[-8].identifier), ctx->begin + (yylsp[-9]), (yylsp[0]) - (yylsp[-9]) + 1); }
#line 2135 "parser.tab.c"
    break;

  case 10: /* FunctionExpression: kFUNCTION Identifier '.' Identifier left_bracket FormalParameterList_opt right_bracket '{' FunctionBody '}'  */
#line 282 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_function_expression(ctx, (yyvsp[-6].identifier), (yyvsp[-4].parameter_list), (yyvsp[-1].statement_list), (yyvsp[-8].identifier), ctx->begin + (yylsp[-9]), (yylsp[0]) - (yylsp[-9]) + 1);
                                  ((function_expression_t*)(yyval.expr))->member_target = TRUE; }
#line 2142 "parser.tab.c"
    break;

  case 11: /* FunctionBody: FunctionStatementList  */
#line 287 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement_list) = (yyvsp[0].statement_list); }
#line 2148 "parser.tab.c"
    break;

  case 12: /* FormalParameterList: Identifier  */
#line 291 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.parameter_list) = new_parameter_list(ctx, (yyvsp[0].identifier)); }
#line 2154 "parser.tab.c"
    break;

  case 13: /* FormalParameterList: FormalParameterList ',' Identifier  */
#line 293 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.parameter_list) = parameter_list_add(ctx, (yyvsp[-2].parameter_list), (yyvsp[0].identifier)); }
#line 2160 "parser.tab.c"
    break;

  case 14: /* FormalParameterList_opt: %empty  */
#line 297 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.parameter_list) = NULL; }
#line 2166 "parser.tab.c"
    break;

  case 15: /* FormalParameterList_opt: FormalParameterList  */
#line 298 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.parameter_list) = (yyvsp[0].parameter_list); }
#line 2172 "parser.tab.c"
    break;

  case 16: /* Statement: Block  */
#line 302 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2178 "parser.tab.c"
    break;

  case 17: /* Statement: VariableStatement  */
#line 303 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2184 "parser.tab.c"
    break;

  case 18: /* Statement: EmptyStatement  */
#line 304 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2190 "parser.tab.c"
    break;

  case 19: /* Statement: FunctionExpression  */
#line 305 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_expression_statement(ctx, (yyloc), (yyvsp[0].expr)); }
#line 2196 "parser.tab.c"
    break;

  case 20: /* Statement: ExpressionStatement  */
#line 306 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2202 "parser.tab.c"
    break;

  case 21: /* Statement: IfStatement  */
#line 307 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2208 "parser.tab.c"
    break;

  case 22: /* Statement: IterationStatement  */
#line 308 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2214 "parser.tab.c"
    break;

  case 23: /* Statement: ContinueStatement  */
#line 309 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2220 "parser.tab.c"
    break;

  case 24: /* Statement: BreakStatement  */
#line 310 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2226 "parser.tab.c"
    break;

  case 25: /* Statement: ReturnStatement  */
#line 311 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2232 "parser.tab.c"
    break;

  case 26: /* Statement: WithStatement  */
#line 312 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2238 "parser.tab.c"
    break;

  case 27: /* Statement: LabelledStatement  */
#line 313 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2244 "parser.tab.c"
    break;

  case 28: /* Statement: SwitchStatement  */
#line 314 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2250 "parser.tab.c"
    break;

  case 29: /* Statement: ThrowStatement  */
#line 315 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2256 "parser.tab.c"
    break;

  case 30: /* Statement: TryStatement  */
#line 316 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2262 "parser.tab.c"
    break;

  case 31: /* Declaration: LexicalDeclaration  */
#line 320 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2268 "parser.tab.c"
    break;

  case 32: /* StatementListItem: Statement  */
#line 324 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2274 "parser.tab.c"
    break;

  case 33: /* StatementListItem: Declaration  */
#line 325 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = (yyvsp[0].statement); }
#line 2280 "parser.tab.c"
    break;

  case 34: /* StatementList: StatementListItem  */
#line 329 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement_list) = new_statement_list(ctx, (yyvsp[0].statement)); }
#line 2286 "parser.tab.c"
    break;

  case 35: /* StatementList: StatementList StatementListItem  */
#line 331 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement_list) = statement_list_add((yyvsp[-1].statement_list), (yyvsp[0].statement)); }
#line 2292 "parser.tab.c"
    break;

  case 36: /* StatementList_opt: %empty  */
#line 335 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement_list) = NULL; }
#line 2298 "parser.tab.c"
    break;

  case 37: /* StatementList_opt: StatementList  */
#line 336 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement_list) = (yyvsp[0].statement_list); }
#line 2304 "parser.tab.c"
    break;

  case 38: /* Block: '{' StatementList '}'  */
#line 340 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_block_statement(ctx, (yylsp[-1]), (yyvsp[-1].statement_list)); }
#line 2310 "parser.tab.c"
    break;

  case 39: /* Block: '{' '}'  */
#line 341 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_block_statement(ctx, (yyloc), NULL); }
#line 2316 "parser.tab.c"
    break;

  case 40: /* LexicalDeclaration: kLET VariableDeclarationList semicolon_opt  */
#line 346 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_var_statement(ctx, TRUE, FALSE, (yyloc), (yyvsp[-1].variable_list)); }
#line 2322 "parser.tab.c"
    break;

  case 41: /* LexicalDeclaration: kCONST VariableDeclarationList semicolon_opt  */
#line 348 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                {
                                    if(ctx->script->version < SCRIPTLANGUAGEVERSION_ES5) {
                                        WARN("const var declaration %s in legacy mode.\n",
                                                debugstr_w((yyvsp[-2].identifier)));
                                        set_error(ctx, (yyloc), JS_E_SYNTAX);
                                        YYABORT;
                                    }
                                    (yyval.statement) = new_var_statement(ctx, TRUE, TRUE, (yyloc), (yyvsp[-1].variable_list));
                                }
#line 2336 "parser.tab.c"
    break;

  case 42: /* LexicalDeclarationNoIn: kLET VariableDeclarationListNoIn semicolon_opt  */
#line 361 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_var_statement(ctx, TRUE, FALSE, (yyloc), (yyvsp[-1].variable_list)); }
#line 2342 "parser.tab.c"
    break;

  case 43: /* LexicalDeclarationNoIn: kCONST VariableDeclarationListNoIn semicolon_opt  */
#line 363 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                {
                                    if(ctx->script->version < SCRIPTLANGUAGEVERSION_ES5) {
                                        WARN("const var declaration %s in legacy mode.\n",
                                                debugstr_w((yyvsp[-2].identifier)));
                                        set_error(ctx, (yyloc), JS_E_SYNTAX);
                                        YYABORT;
                                    }
                                    (yyval.statement) = new_var_statement(ctx, TRUE, TRUE, (yyloc), (yyvsp[-1].variable_list));
                                }
#line 2356 "parser.tab.c"
    break;

  case 44: /* VariableStatement: kVAR VariableDeclarationList semicolon_opt  */
#line 376 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_var_statement(ctx, FALSE, FALSE, (yyloc), (yyvsp[-1].variable_list)); }
#line 2362 "parser.tab.c"
    break;

  case 45: /* VariableDeclarationList: VariableDeclaration  */
#line 380 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.variable_list) = new_variable_list(ctx, (yyvsp[0].variable_declaration)); }
#line 2368 "parser.tab.c"
    break;

  case 46: /* VariableDeclarationList: VariableDeclarationList ',' VariableDeclaration  */
#line 382 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.variable_list) = variable_list_add(ctx, (yyvsp[-2].variable_list), (yyvsp[0].variable_declaration)); }
#line 2374 "parser.tab.c"
    break;

  case 47: /* VariableDeclarationListNoIn: VariableDeclarationNoIn  */
#line 387 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.variable_list) = new_variable_list(ctx, (yyvsp[0].variable_declaration)); }
#line 2380 "parser.tab.c"
    break;

  case 48: /* VariableDeclarationListNoIn: VariableDeclarationListNoIn ',' VariableDeclarationNoIn  */
#line 389 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.variable_list) = variable_list_add(ctx, (yyvsp[-2].variable_list), (yyvsp[0].variable_declaration)); }
#line 2386 "parser.tab.c"
    break;

  case 49: /* VariableDeclaration: Identifier Initialiser_opt  */
#line 394 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.variable_declaration) = new_variable_declaration(ctx, (yyvsp[-1].identifier), (yyvsp[0].expr)); }
#line 2392 "parser.tab.c"
    break;

  case 50: /* VariableDeclarationNoIn: Identifier InitialiserNoIn_opt  */
#line 399 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.variable_declaration) = new_variable_declaration(ctx, (yyvsp[-1].identifier), (yyvsp[0].expr)); }
#line 2398 "parser.tab.c"
    break;

  case 51: /* Initialiser_opt: %empty  */
#line 403 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = NULL; }
#line 2404 "parser.tab.c"
    break;

  case 52: /* Initialiser_opt: Initialiser  */
#line 404 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2410 "parser.tab.c"
    break;

  case 53: /* Initialiser: '=' AssignmentExpression  */
#line 409 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2416 "parser.tab.c"
    break;

  case 54: /* InitialiserNoIn_opt: %empty  */
#line 413 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = NULL; }
#line 2422 "parser.tab.c"
    break;

  case 55: /* InitialiserNoIn_opt: InitialiserNoIn  */
#line 414 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2428 "parser.tab.c"
    break;

  case 56: /* InitialiserNoIn: '=' AssignmentExpressionNoIn  */
#line 419 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2434 "parser.tab.c"
    break;

  case 57: /* EmptyStatement: ';'  */
#line 423 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_statement(ctx, STAT_EMPTY, 0, (yyloc)); }
#line 2440 "parser.tab.c"
    break;

  case 58: /* ExpressionStatement: Expression semicolon_opt  */
#line 428 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_expression_statement(ctx, (yyloc),  (yyvsp[-1].expr)); }
#line 2446 "parser.tab.c"
    break;

  case 59: /* IfStatement: kIF left_bracket Expression_err right_bracket Statement kELSE Statement  */
#line 433 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_if_statement(ctx, (yyloc), (yyvsp[-4].expr), (yyvsp[-2].statement), (yyvsp[0].statement)); }
#line 2452 "parser.tab.c"
    break;

  case 60: /* IfStatement: kIF left_bracket Expression_err right_bracket Statement  */
#line 435 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_if_statement(ctx, (yyloc), (yyvsp[-2].expr), (yyvsp[0].statement), NULL); }
#line 2458 "parser.tab.c"
    break;

  case 61: /* IterationStatement: kDO Statement kWHILE left_bracket Expression_err right_bracket semicolon_opt  */
#line 440 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_while_statement(ctx, (yylsp[-4]), TRUE, (yyvsp[-2].expr), (yyvsp[-5].statement)); }
#line 2464 "parser.tab.c"
    break;

  case 62: /* IterationStatement: kWHILE left_bracket Expression_err right_bracket Statement  */
#line 442 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_while_statement(ctx, (yyloc), FALSE, (yyvsp[-2].expr), (yyvsp[0].statement)); }
#line 2470 "parser.tab.c"
    break;

  case 63: /* $@1: %empty  */
#line 444 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { if(!explicit_error(ctx, (yyvsp[0].expr), ';')) YYABORT; }
#line 2476 "parser.tab.c"
    break;

  case 64: /* $@2: %empty  */
#line 446 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { if(!explicit_error(ctx, (yyvsp[0].expr), ';')) YYABORT; }
#line 2482 "parser.tab.c"
    break;

  case 65: /* IterationStatement: kFOR left_bracket ExpressionNoIn_opt $@1 semicolon Expression_opt $@2 semicolon Expression_opt right_bracket Statement  */
#line 448 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_for_statement(ctx, (yylsp[-8]), NULL, (yyvsp[-8].expr), (yyvsp[-5].expr), (yylsp[-5]), (yyvsp[-2].expr), (yylsp[-2]), (yyvsp[0].statement)); }
#line 2488 "parser.tab.c"
    break;

  case 66: /* $@3: %empty  */
#line 450 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { if(!explicit_error(ctx, (yyvsp[0].variable_list), ';')) YYABORT; }
#line 2494 "parser.tab.c"
    break;

  case 67: /* $@4: %empty  */
#line 452 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { if(!explicit_error(ctx, (yyvsp[0].expr), ';')) YYABORT; }
#line 2500 "parser.tab.c"
    break;

  case 68: /* IterationStatement: kFOR left_bracket kVAR VariableDeclarationListNoIn $@3 semicolon Expression_opt $@4 semicolon Expression_opt right_bracket Statement  */
#line 454 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_for_statement(ctx, (yylsp[-9]), (yyvsp[-8].variable_list) ? (yyvsp[-8].variable_list)->head : NULL, NULL, (yyvsp[-5].expr), (yylsp[-5]), (yyvsp[-2].expr), (yylsp[-2]), (yyvsp[0].statement)); }
#line 2506 "parser.tab.c"
    break;

  case 69: /* IterationStatement: kFOR left_bracket LeftHandSideExpression kIN Expression_err right_bracket Statement  */
#line 456 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_forin_statement(ctx, (yyloc), NULL, (yyvsp[-4].expr), (yyvsp[-2].expr), (yyvsp[0].statement)); }
#line 2512 "parser.tab.c"
    break;

  case 70: /* IterationStatement: kFOR left_bracket kVAR VariableDeclarationNoIn kIN Expression_err right_bracket Statement  */
#line 458 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_forin_statement(ctx, (yyloc),  (yyvsp[-4].variable_declaration), NULL, (yyvsp[-2].expr), (yyvsp[0].statement)); }
#line 2518 "parser.tab.c"
    break;

  case 71: /* $@5: %empty  */
#line 460 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { if(!explicit_error(ctx, (yyvsp[0].statement), ';')) YYABORT; }
#line 2524 "parser.tab.c"
    break;

  case 72: /* $@6: %empty  */
#line 462 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { if(!explicit_error(ctx, (yyvsp[0].expr), ';')) YYABORT; }
#line 2530 "parser.tab.c"
    break;

  case 73: /* IterationStatement: kFOR left_bracket LexicalDeclarationNoIn $@5 Expression_opt $@6 semicolon Expression_opt right_bracket Statement  */
#line 464 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_for_statement(ctx, (yylsp[-7]), ((var_statement_t *)(yyvsp[-7].statement))->variable_list,
                                  NULL, (yyvsp[-5].expr), (yylsp[-5]), (yyvsp[-2].expr), (yylsp[-2]), (yyvsp[0].statement)); }
#line 2537 "parser.tab.c"
    break;

  case 74: /* ContinueStatement: kCONTINUE Identifier_opt semicolon_opt  */
#line 470 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_continue_statement(ctx, (yyloc), (yyvsp[-1].identifier)); }
#line 2543 "parser.tab.c"
    break;

  case 75: /* BreakStatement: kBREAK Identifier_opt semicolon_opt  */
#line 475 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_break_statement(ctx, (yyloc), (yyvsp[-1].identifier)); }
#line 2549 "parser.tab.c"
    break;

  case 76: /* ReturnStatement: kRETURN Expression_opt semicolon_opt  */
#line 480 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_return_statement(ctx, (yyloc), (yyvsp[-1].expr)); }
#line 2555 "parser.tab.c"
    break;

  case 77: /* WithStatement: kWITH left_bracket Expression right_bracket Statement  */
#line 485 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_with_statement(ctx, (yyloc), (yyvsp[-2].expr), (yyvsp[0].statement)); }
#line 2561 "parser.tab.c"
    break;

  case 78: /* LabelledStatement: tIdentifier ':' Statement  */
#line 490 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_labelled_statement(ctx, (yyloc), (yyvsp[-2].identifier), (yyvsp[0].statement)); }
#line 2567 "parser.tab.c"
    break;

  case 79: /* LabelledStatement: kGET ':' Statement  */
#line 496 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_labelled_statement(ctx, (yyloc), (yyvsp[-2].identifier), (yyvsp[0].statement)); }
#line 2573 "parser.tab.c"
    break;

  case 80: /* LabelledStatement: kSET ':' Statement  */
#line 497 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_labelled_statement(ctx, (yyloc), (yyvsp[-2].identifier), (yyvsp[0].statement)); }
#line 2579 "parser.tab.c"
    break;

  case 81: /* LabelledStatement: kLET ':' Statement  */
#line 498 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_labelled_statement(ctx, (yyloc), (yyvsp[-2].identifier), (yyvsp[0].statement)); }
#line 2585 "parser.tab.c"
    break;

  case 82: /* SwitchStatement: kSWITCH left_bracket Expression right_bracket CaseBlock  */
#line 503 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_switch_statement(ctx, (yyloc), (yyvsp[-2].expr), (yyvsp[0].case_clausule)); }
#line 2591 "parser.tab.c"
    break;

  case 83: /* CaseBlock: '{' CaseClausules_opt '}'  */
#line 508 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_clausule) = new_case_block(ctx, (yyvsp[-1].case_list), NULL, NULL); }
#line 2597 "parser.tab.c"
    break;

  case 84: /* CaseBlock: '{' CaseClausules_opt DefaultClausule CaseClausules_opt '}'  */
#line 510 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_clausule) = new_case_block(ctx, (yyvsp[-3].case_list), (yyvsp[-2].case_clausule), (yyvsp[-1].case_list)); }
#line 2603 "parser.tab.c"
    break;

  case 85: /* CaseClausules_opt: %empty  */
#line 514 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_list) = NULL; }
#line 2609 "parser.tab.c"
    break;

  case 86: /* CaseClausules_opt: CaseClausules  */
#line 515 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_list) = (yyvsp[0].case_list); }
#line 2615 "parser.tab.c"
    break;

  case 87: /* CaseClausules: CaseClausule  */
#line 519 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_list) = new_case_list(ctx, (yyvsp[0].case_clausule)); }
#line 2621 "parser.tab.c"
    break;

  case 88: /* CaseClausules: CaseClausules CaseClausule  */
#line 521 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_list) = case_list_add(ctx, (yyvsp[-1].case_list), (yyvsp[0].case_clausule)); }
#line 2627 "parser.tab.c"
    break;

  case 89: /* CaseClausule: kCASE Expression ':' StatementList_opt  */
#line 526 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_clausule) = new_case_clausule(ctx, (yyloc), (yyvsp[-2].expr), (yyvsp[0].statement_list)); }
#line 2633 "parser.tab.c"
    break;

  case 90: /* DefaultClausule: kDEFAULT ':' StatementList_opt  */
#line 531 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.case_clausule) = new_case_clausule(ctx, (yyloc), NULL, (yyvsp[0].statement_list)); }
#line 2639 "parser.tab.c"
    break;

  case 91: /* ThrowStatement: kTHROW Expression semicolon_opt  */
#line 536 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_throw_statement(ctx, (yyloc), (yyvsp[-1].expr)); }
#line 2645 "parser.tab.c"
    break;

  case 92: /* TryStatement: kTRY Block Catch  */
#line 540 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_try_statement(ctx, (yyvsp[-1].statement), (yyvsp[0].catch_block), NULL, 0); }
#line 2651 "parser.tab.c"
    break;

  case 93: /* TryStatement: kTRY Block Finally  */
#line 541 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_try_statement(ctx, (yyvsp[-1].statement), NULL, (yyvsp[0].statement), (yylsp[0])); }
#line 2657 "parser.tab.c"
    break;

  case 94: /* TryStatement: kTRY Block Catch Finally  */
#line 543 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.statement) = new_try_statement(ctx, (yyvsp[-2].statement), (yyvsp[-1].catch_block), (yyvsp[0].statement), (yylsp[0])); }
#line 2663 "parser.tab.c"
    break;

  case 95: /* Catch: kCATCH left_bracket Identifier right_bracket Block  */
#line 548 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.catch_block) = new_catch_block(ctx, (yyvsp[-2].identifier), (yyvsp[0].statement)); }
#line 2669 "parser.tab.c"
    break;

  case 96: /* Finally: kFINALLY Block  */
#line 552 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyloc) = (yylsp[0]); (yyval.statement) = (yyvsp[0].statement); }
#line 2675 "parser.tab.c"
    break;

  case 97: /* Expression_opt: %empty  */
#line 556 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = NULL; }
#line 2681 "parser.tab.c"
    break;

  case 98: /* Expression_opt: Expression  */
#line 557 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2687 "parser.tab.c"
    break;

  case 99: /* Expression_err: Expression  */
#line 560 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2693 "parser.tab.c"
    break;

  case 100: /* Expression_err: error  */
#line 561 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { set_error(ctx, (yyloc), JS_E_SYNTAX); YYABORT; }
#line 2699 "parser.tab.c"
    break;

  case 101: /* Expression: AssignmentExpression  */
#line 565 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2705 "parser.tab.c"
    break;

  case 102: /* Expression: Expression ',' AssignmentExpression  */
#line 567 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_COMMA, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2711 "parser.tab.c"
    break;

  case 103: /* ExpressionNoIn_opt: %empty  */
#line 571 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = NULL; }
#line 2717 "parser.tab.c"
    break;

  case 104: /* ExpressionNoIn_opt: ExpressionNoIn  */
#line 572 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2723 "parser.tab.c"
    break;

  case 105: /* ExpressionNoIn: AssignmentExpressionNoIn  */
#line 577 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2729 "parser.tab.c"
    break;

  case 106: /* ExpressionNoIn: ExpressionNoIn ',' AssignmentExpressionNoIn  */
#line 579 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_COMMA, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2735 "parser.tab.c"
    break;

  case 107: /* AssignOper: tAssignOper  */
#line 582 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.ival) = (yyvsp[0].ival); }
#line 2741 "parser.tab.c"
    break;

  case 108: /* AssignOper: kDIVEQ  */
#line 583 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.ival) = EXPR_ASSIGNDIV; }
#line 2747 "parser.tab.c"
    break;

  case 109: /* AssignmentExpression: ConditionalExpression  */
#line 587 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2753 "parser.tab.c"
    break;

  case 110: /* AssignmentExpression: LeftHandSideExpression '=' AssignmentExpression  */
#line 589 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_ASSIGN, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2759 "parser.tab.c"
    break;

  case 111: /* AssignmentExpression: LeftHandSideExpression AssignOper AssignmentExpression  */
#line 591 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, (yyvsp[-1].ival), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2765 "parser.tab.c"
    break;

  case 112: /* AssignmentExpressionNoIn: ConditionalExpressionNoIn  */
#line 596 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2771 "parser.tab.c"
    break;

  case 113: /* AssignmentExpressionNoIn: LeftHandSideExpression '=' AssignmentExpressionNoIn  */
#line 598 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_ASSIGN, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2777 "parser.tab.c"
    break;

  case 114: /* AssignmentExpressionNoIn: LeftHandSideExpression AssignOper AssignmentExpressionNoIn  */
#line 600 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, (yyvsp[-1].ival), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2783 "parser.tab.c"
    break;

  case 115: /* ConditionalExpression: LogicalORExpression  */
#line 604 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2789 "parser.tab.c"
    break;

  case 116: /* ConditionalExpression: LogicalORExpression '?' AssignmentExpression ':' AssignmentExpression  */
#line 606 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_conditional_expression(ctx, (yyvsp[-4].expr), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2795 "parser.tab.c"
    break;

  case 117: /* ConditionalExpressionNoIn: LogicalORExpressionNoIn  */
#line 611 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2801 "parser.tab.c"
    break;

  case 118: /* ConditionalExpressionNoIn: LogicalORExpressionNoIn '?' AssignmentExpressionNoIn ':' AssignmentExpressionNoIn  */
#line 613 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_conditional_expression(ctx, (yyvsp[-4].expr), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2807 "parser.tab.c"
    break;

  case 119: /* LogicalORExpression: LogicalANDExpression  */
#line 617 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2813 "parser.tab.c"
    break;

  case 120: /* LogicalORExpression: LogicalORExpression tOROR LogicalANDExpression  */
#line 619 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_OR, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2819 "parser.tab.c"
    break;

  case 121: /* LogicalORExpressionNoIn: LogicalANDExpressionNoIn  */
#line 624 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2825 "parser.tab.c"
    break;

  case 122: /* LogicalORExpressionNoIn: LogicalORExpressionNoIn tOROR LogicalANDExpressionNoIn  */
#line 626 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_OR, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2831 "parser.tab.c"
    break;

  case 123: /* LogicalANDExpression: BitwiseORExpression  */
#line 630 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2837 "parser.tab.c"
    break;

  case 124: /* LogicalANDExpression: LogicalANDExpression tANDAND BitwiseORExpression  */
#line 632 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_AND, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2843 "parser.tab.c"
    break;

  case 125: /* LogicalANDExpressionNoIn: BitwiseORExpressionNoIn  */
#line 637 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2849 "parser.tab.c"
    break;

  case 126: /* LogicalANDExpressionNoIn: LogicalANDExpressionNoIn tANDAND BitwiseORExpressionNoIn  */
#line 639 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_AND, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2855 "parser.tab.c"
    break;

  case 127: /* BitwiseORExpression: BitwiseXORExpression  */
#line 643 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                 { (yyval.expr) = (yyvsp[0].expr); }
#line 2861 "parser.tab.c"
    break;

  case 128: /* BitwiseORExpression: BitwiseORExpression '|' BitwiseXORExpression  */
#line 645 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_BOR, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2867 "parser.tab.c"
    break;

  case 129: /* BitwiseORExpressionNoIn: BitwiseXORExpressionNoIn  */
#line 650 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2873 "parser.tab.c"
    break;

  case 130: /* BitwiseORExpressionNoIn: BitwiseORExpressionNoIn '|' BitwiseXORExpressionNoIn  */
#line 652 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_BOR, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2879 "parser.tab.c"
    break;

  case 131: /* BitwiseXORExpression: BitwiseANDExpression  */
#line 656 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2885 "parser.tab.c"
    break;

  case 132: /* BitwiseXORExpression: BitwiseXORExpression '^' BitwiseANDExpression  */
#line 658 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_BXOR, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2891 "parser.tab.c"
    break;

  case 133: /* BitwiseXORExpressionNoIn: BitwiseANDExpressionNoIn  */
#line 663 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2897 "parser.tab.c"
    break;

  case 134: /* BitwiseXORExpressionNoIn: BitwiseXORExpressionNoIn '^' BitwiseANDExpressionNoIn  */
#line 665 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_BXOR, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2903 "parser.tab.c"
    break;

  case 135: /* BitwiseANDExpression: EqualityExpression  */
#line 669 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2909 "parser.tab.c"
    break;

  case 136: /* BitwiseANDExpression: BitwiseANDExpression '&' EqualityExpression  */
#line 671 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_BAND, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2915 "parser.tab.c"
    break;

  case 137: /* BitwiseANDExpressionNoIn: EqualityExpressionNoIn  */
#line 676 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2921 "parser.tab.c"
    break;

  case 138: /* BitwiseANDExpressionNoIn: BitwiseANDExpressionNoIn '&' EqualityExpressionNoIn  */
#line 678 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_BAND, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2927 "parser.tab.c"
    break;

  case 139: /* EqualityExpression: RelationalExpression  */
#line 682 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2933 "parser.tab.c"
    break;

  case 140: /* EqualityExpression: EqualityExpression tEqOper RelationalExpression  */
#line 684 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, (yyvsp[-1].ival), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2939 "parser.tab.c"
    break;

  case 141: /* EqualityExpressionNoIn: RelationalExpressionNoIn  */
#line 688 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                    { (yyval.expr) = (yyvsp[0].expr); }
#line 2945 "parser.tab.c"
    break;

  case 142: /* EqualityExpressionNoIn: EqualityExpressionNoIn tEqOper RelationalExpressionNoIn  */
#line 690 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, (yyvsp[-1].ival), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2951 "parser.tab.c"
    break;

  case 143: /* RelationalExpression: ShiftExpression  */
#line 694 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2957 "parser.tab.c"
    break;

  case 144: /* RelationalExpression: RelationalExpression tRelOper ShiftExpression  */
#line 696 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, (yyvsp[-1].ival), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2963 "parser.tab.c"
    break;

  case 145: /* RelationalExpression: RelationalExpression kINSTANCEOF ShiftExpression  */
#line 698 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_INSTANCEOF, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2969 "parser.tab.c"
    break;

  case 146: /* RelationalExpression: RelationalExpression kIN ShiftExpression  */
#line 700 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_IN, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2975 "parser.tab.c"
    break;

  case 147: /* RelationalExpressionNoIn: ShiftExpression  */
#line 704 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2981 "parser.tab.c"
    break;

  case 148: /* RelationalExpressionNoIn: RelationalExpressionNoIn tRelOper ShiftExpression  */
#line 706 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, (yyvsp[-1].ival), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2987 "parser.tab.c"
    break;

  case 149: /* RelationalExpressionNoIn: RelationalExpressionNoIn kINSTANCEOF ShiftExpression  */
#line 708 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_INSTANCEOF, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 2993 "parser.tab.c"
    break;

  case 150: /* ShiftExpression: AdditiveExpression  */
#line 712 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 2999 "parser.tab.c"
    break;

  case 151: /* ShiftExpression: ShiftExpression tShiftOper AdditiveExpression  */
#line 714 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, (yyvsp[-1].ival), (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 3005 "parser.tab.c"
    break;

  case 152: /* AdditiveExpression: MultiplicativeExpression  */
#line 719 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3011 "parser.tab.c"
    break;

  case 153: /* AdditiveExpression: AdditiveExpression '+' MultiplicativeExpression  */
#line 721 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_ADD, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 3017 "parser.tab.c"
    break;

  case 154: /* AdditiveExpression: AdditiveExpression '-' MultiplicativeExpression  */
#line 723 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_SUB, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 3023 "parser.tab.c"
    break;

  case 155: /* MultiplicativeExpression: UnaryExpression  */
#line 727 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3029 "parser.tab.c"
    break;

  case 156: /* MultiplicativeExpression: MultiplicativeExpression '*' UnaryExpression  */
#line 729 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_MUL, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 3035 "parser.tab.c"
    break;

  case 157: /* MultiplicativeExpression: MultiplicativeExpression '/' UnaryExpression  */
#line 731 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_DIV, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 3041 "parser.tab.c"
    break;

  case 158: /* MultiplicativeExpression: MultiplicativeExpression '%' UnaryExpression  */
#line 733 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_MOD, (yyvsp[-2].expr), (yyvsp[0].expr)); }
#line 3047 "parser.tab.c"
    break;

  case 159: /* UnaryExpression: PostfixExpression  */
#line 737 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3053 "parser.tab.c"
    break;

  case 160: /* UnaryExpression: kDELETE UnaryExpression  */
#line 739 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_DELETE, (yyvsp[0].expr)); }
#line 3059 "parser.tab.c"
    break;

  case 161: /* UnaryExpression: kVOID UnaryExpression  */
#line 740 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_VOID, (yyvsp[0].expr)); }
#line 3065 "parser.tab.c"
    break;

  case 162: /* UnaryExpression: kTYPEOF UnaryExpression  */
#line 742 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_TYPEOF, (yyvsp[0].expr)); }
#line 3071 "parser.tab.c"
    break;

  case 163: /* UnaryExpression: tINC UnaryExpression  */
#line 743 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_PREINC, (yyvsp[0].expr)); }
#line 3077 "parser.tab.c"
    break;

  case 164: /* UnaryExpression: tDEC UnaryExpression  */
#line 744 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_PREDEC, (yyvsp[0].expr)); }
#line 3083 "parser.tab.c"
    break;

  case 165: /* UnaryExpression: '+' UnaryExpression  */
#line 745 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_PLUS, (yyvsp[0].expr)); }
#line 3089 "parser.tab.c"
    break;

  case 166: /* UnaryExpression: '-' UnaryExpression  */
#line 746 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_MINUS, (yyvsp[0].expr)); }
#line 3095 "parser.tab.c"
    break;

  case 167: /* UnaryExpression: '~' UnaryExpression  */
#line 747 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_BITNEG, (yyvsp[0].expr)); }
#line 3101 "parser.tab.c"
    break;

  case 168: /* UnaryExpression: '!' UnaryExpression  */
#line 748 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_LOGNEG, (yyvsp[0].expr)); }
#line 3107 "parser.tab.c"
    break;

  case 169: /* PostfixExpression: LeftHandSideExpression  */
#line 753 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3113 "parser.tab.c"
    break;

  case 170: /* PostfixExpression: LeftHandSideExpression tINC  */
#line 755 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_POSTINC, (yyvsp[-1].expr)); }
#line 3119 "parser.tab.c"
    break;

  case 171: /* PostfixExpression: LeftHandSideExpression tDEC  */
#line 757 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_unary_expression(ctx, EXPR_POSTDEC, (yyvsp[-1].expr)); }
#line 3125 "parser.tab.c"
    break;

  case 172: /* LeftHandSideExpression: NewExpression  */
#line 762 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3131 "parser.tab.c"
    break;

  case 173: /* LeftHandSideExpression: CallExpression  */
#line 763 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3137 "parser.tab.c"
    break;

  case 174: /* NewExpression: MemberExpression  */
#line 767 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3143 "parser.tab.c"
    break;

  case 175: /* NewExpression: kNEW NewExpression  */
#line 768 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_new_expression(ctx, (yyvsp[0].expr), NULL); }
#line 3149 "parser.tab.c"
    break;

  case 176: /* MemberExpression: PrimaryExpression  */
#line 772 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3155 "parser.tab.c"
    break;

  case 177: /* MemberExpression: FunctionExpression  */
#line 773 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3161 "parser.tab.c"
    break;

  case 178: /* MemberExpression: MemberExpression '[' Expression ']'  */
#line 775 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_ARRAY, (yyvsp[-3].expr), (yyvsp[-1].expr)); }
#line 3167 "parser.tab.c"
    break;

  case 179: /* MemberExpression: MemberExpression '.' IdentifierName  */
#line 777 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_member_expression(ctx, (yyvsp[-2].expr), (yyvsp[0].identifier)); }
#line 3173 "parser.tab.c"
    break;

  case 180: /* MemberExpression: kNEW MemberExpression Arguments  */
#line 779 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_new_expression(ctx, (yyvsp[-1].expr), (yyvsp[0].argument_list)); }
#line 3179 "parser.tab.c"
    break;

  case 181: /* CallExpression: MemberExpression Arguments  */
#line 784 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_call_expression(ctx, (yyvsp[-1].expr), (yyvsp[0].argument_list)); }
#line 3185 "parser.tab.c"
    break;

  case 182: /* CallExpression: CallExpression Arguments  */
#line 786 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_call_expression(ctx, (yyvsp[-1].expr), (yyvsp[0].argument_list)); }
#line 3191 "parser.tab.c"
    break;

  case 183: /* CallExpression: CallExpression '[' Expression ']'  */
#line 788 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_binary_expression(ctx, EXPR_ARRAY, (yyvsp[-3].expr), (yyvsp[-1].expr)); }
#line 3197 "parser.tab.c"
    break;

  case 184: /* CallExpression: CallExpression '.' IdentifierName  */
#line 790 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_member_expression(ctx, (yyvsp[-2].expr), (yyvsp[0].identifier)); }
#line 3203 "parser.tab.c"
    break;

  case 185: /* Arguments: '(' ')'  */
#line 794 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.argument_list) = NULL; }
#line 3209 "parser.tab.c"
    break;

  case 186: /* Arguments: '(' ArgumentList ')'  */
#line 795 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.argument_list) = (yyvsp[-1].argument_list); }
#line 3215 "parser.tab.c"
    break;

  case 187: /* ArgumentList: AssignmentExpression  */
#line 799 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.argument_list) = new_argument_list(ctx, (yyvsp[0].expr)); }
#line 3221 "parser.tab.c"
    break;

  case 188: /* ArgumentList: ArgumentList ',' AssignmentExpression  */
#line 801 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.argument_list) = argument_list_add(ctx, (yyvsp[-2].argument_list), (yyvsp[0].expr)); }
#line 3227 "parser.tab.c"
    break;

  case 189: /* PrimaryExpression: kTHIS  */
#line 805 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_expression(ctx, EXPR_THIS, 0); }
#line 3233 "parser.tab.c"
    break;

  case 190: /* PrimaryExpression: tIdentifier  */
#line 807 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_identifier_expression(ctx, (yyvsp[0].identifier)); }
#line 3239 "parser.tab.c"
    break;

  case 191: /* PrimaryExpression: kGET  */
#line 808 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_identifier_expression(ctx, (yyvsp[0].identifier)); }
#line 3245 "parser.tab.c"
    break;

  case 192: /* PrimaryExpression: kSET  */
#line 809 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_identifier_expression(ctx, (yyvsp[0].identifier)); }
#line 3251 "parser.tab.c"
    break;

  case 193: /* PrimaryExpression: kLET  */
#line 810 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_identifier_expression(ctx, (yyvsp[0].identifier)); }
#line 3257 "parser.tab.c"
    break;

  case 194: /* PrimaryExpression: Literal  */
#line 811 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_literal_expression(ctx, (yyvsp[0].literal)); }
#line 3263 "parser.tab.c"
    break;

  case 195: /* PrimaryExpression: ArrayLiteral  */
#line 812 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3269 "parser.tab.c"
    break;

  case 196: /* PrimaryExpression: ObjectLiteral  */
#line 813 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[0].expr); }
#line 3275 "parser.tab.c"
    break;

  case 197: /* PrimaryExpression: '(' Expression ')'  */
#line 814 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = (yyvsp[-1].expr); }
#line 3281 "parser.tab.c"
    break;

  case 198: /* ArrayLiteral: '[' ']'  */
#line 818 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_array_literal_expression(ctx, NULL, 0); }
#line 3287 "parser.tab.c"
    break;

  case 199: /* ArrayLiteral: '[' Elision ']'  */
#line 819 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_array_literal_expression(ctx, NULL, (yyvsp[-1].ival)+1); }
#line 3293 "parser.tab.c"
    break;

  case 200: /* ArrayLiteral: '[' ElementList ']'  */
#line 820 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_array_literal_expression(ctx, (yyvsp[-1].element_list), 0); }
#line 3299 "parser.tab.c"
    break;

  case 201: /* ArrayLiteral: '[' ElementList ',' Elision_opt ']'  */
#line 822 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_array_literal_expression(ctx, (yyvsp[-3].element_list), (yyvsp[-1].ival)+1); }
#line 3305 "parser.tab.c"
    break;

  case 202: /* ElementList: Elision_opt AssignmentExpression  */
#line 827 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.element_list) = new_element_list(ctx, (yyvsp[-1].ival), (yyvsp[0].expr)); }
#line 3311 "parser.tab.c"
    break;

  case 203: /* ElementList: ElementList ',' Elision_opt AssignmentExpression  */
#line 829 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.element_list) = element_list_add(ctx, (yyvsp[-3].element_list), (yyvsp[-1].ival), (yyvsp[0].expr)); }
#line 3317 "parser.tab.c"
    break;

  case 204: /* Elision: ','  */
#line 833 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.ival) = 1; }
#line 3323 "parser.tab.c"
    break;

  case 205: /* Elision: Elision ','  */
#line 834 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.ival) = (yyvsp[-1].ival) + 1; }
#line 3329 "parser.tab.c"
    break;

  case 206: /* Elision_opt: %empty  */
#line 838 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.ival) = 0; }
#line 3335 "parser.tab.c"
    break;

  case 207: /* Elision_opt: Elision  */
#line 839 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.ival) = (yyvsp[0].ival); }
#line 3341 "parser.tab.c"
    break;

  case 208: /* ObjectLiteral: '{' '}'  */
#line 843 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_prop_and_value_expression(ctx, NULL); }
#line 3347 "parser.tab.c"
    break;

  case 209: /* ObjectLiteral: '{' PropertyNameAndValueList '}'  */
#line 845 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_prop_and_value_expression(ctx, (yyvsp[-1].property_list)); }
#line 3353 "parser.tab.c"
    break;

  case 210: /* ObjectLiteral: '{' PropertyNameAndValueList ',' '}'  */
#line 847 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
        {
            if(ctx->script->version < 2) {
                WARN("Trailing comma in object literal is illegal in legacy mode.\n");
                set_error(ctx, (yylsp[-1]), JS_E_SYNTAX);
                YYABORT;
            }
            (yyval.expr) = new_prop_and_value_expression(ctx, (yyvsp[-2].property_list));
        }
#line 3366 "parser.tab.c"
    break;

  case 211: /* PropertyNameAndValueList: PropertyDefinition  */
#line 858 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.property_list) = new_property_list(ctx, (yyvsp[0].property_definition)); }
#line 3372 "parser.tab.c"
    break;

  case 212: /* PropertyNameAndValueList: PropertyNameAndValueList ',' PropertyDefinition  */
#line 860 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.property_list) = property_list_add(ctx, (yyvsp[-2].property_list), (yyvsp[0].property_definition)); }
#line 3378 "parser.tab.c"
    break;

  case 213: /* PropertyDefinition: PropertyName ':' AssignmentExpression  */
#line 865 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.property_definition) = new_property_definition(ctx, PROPERTY_DEFINITION_VALUE, (yyvsp[-2].literal), (yyvsp[0].expr)); }
#line 3384 "parser.tab.c"
    break;

  case 214: /* PropertyDefinition: kGET PropertyName GetterSetterMethod  */
#line 867 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.property_definition) = new_property_definition(ctx, PROPERTY_DEFINITION_GETTER, (yyvsp[-1].literal), (yyvsp[0].expr)); }
#line 3390 "parser.tab.c"
    break;

  case 215: /* PropertyDefinition: kSET PropertyName GetterSetterMethod  */
#line 869 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.property_definition) = new_property_definition(ctx, PROPERTY_DEFINITION_SETTER, (yyvsp[-1].literal), (yyvsp[0].expr)); }
#line 3396 "parser.tab.c"
    break;

  case 216: /* GetterSetterMethod: left_bracket FormalParameterList_opt right_bracket '{' FunctionBody '}'  */
#line 873 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.expr) = new_function_expression(ctx, NULL, (yyvsp[-4].parameter_list), (yyvsp[-1].statement_list), NULL, ctx->begin + (yylsp[-5]), (yylsp[0]) - (yylsp[-5]) + 1); }
#line 3402 "parser.tab.c"
    break;

  case 217: /* PropertyName: IdentifierName  */
#line 877 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = new_string_literal(ctx, compiler_alloc_string_len(ctx->compiler, (yyvsp[0].identifier), lstrlenW((yyvsp[0].identifier)))); }
#line 3408 "parser.tab.c"
    break;

  case 218: /* PropertyName: tStringLiteral  */
#line 878 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = new_string_literal(ctx, (yyvsp[0].str)); }
#line 3414 "parser.tab.c"
    break;

  case 219: /* PropertyName: tNumericLiteral  */
#line 879 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = (yyvsp[0].literal); }
#line 3420 "parser.tab.c"
    break;

  case 220: /* Identifier_opt: %empty  */
#line 883 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = NULL; }
#line 3426 "parser.tab.c"
    break;

  case 221: /* Identifier_opt: Identifier  */
#line 884 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3432 "parser.tab.c"
    break;

  case 222: /* Identifier: tIdentifier  */
#line 887 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3438 "parser.tab.c"
    break;

  case 223: /* Identifier: ES5Keyword  */
#line 888 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3444 "parser.tab.c"
    break;

  case 224: /* IdentifierName: tIdentifier  */
#line 892 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3450 "parser.tab.c"
    break;

  case 225: /* IdentifierName: ReservedAsIdentifier  */
#line 894 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
        {
            if(ctx->script->version < SCRIPTLANGUAGEVERSION_ES5) {
                WARN("%s keyword used as an identifier in legacy mode.\n",
                     debugstr_w((yyvsp[0].identifier)));
                set_error(ctx, (yyloc), JS_E_SYNTAX);
                YYABORT;
            }
            (yyval.identifier) = (yyvsp[0].identifier);
        }
#line 3464 "parser.tab.c"
    break;

  case 226: /* ReservedAsIdentifier: kBREAK  */
#line 905 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3470 "parser.tab.c"
    break;

  case 227: /* ReservedAsIdentifier: kCASE  */
#line 906 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3476 "parser.tab.c"
    break;

  case 228: /* ReservedAsIdentifier: kCATCH  */
#line 907 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3482 "parser.tab.c"
    break;

  case 229: /* ReservedAsIdentifier: kCONST  */
#line 908 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3488 "parser.tab.c"
    break;

  case 230: /* ReservedAsIdentifier: kCONTINUE  */
#line 909 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3494 "parser.tab.c"
    break;

  case 231: /* ReservedAsIdentifier: kDEFAULT  */
#line 910 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3500 "parser.tab.c"
    break;

  case 232: /* ReservedAsIdentifier: kDELETE  */
#line 911 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3506 "parser.tab.c"
    break;

  case 233: /* ReservedAsIdentifier: kDO  */
#line 912 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3512 "parser.tab.c"
    break;

  case 234: /* ReservedAsIdentifier: kELSE  */
#line 913 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3518 "parser.tab.c"
    break;

  case 235: /* ReservedAsIdentifier: kFALSE  */
#line 914 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3524 "parser.tab.c"
    break;

  case 236: /* ReservedAsIdentifier: kFINALLY  */
#line 915 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3530 "parser.tab.c"
    break;

  case 237: /* ReservedAsIdentifier: kFOR  */
#line 916 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3536 "parser.tab.c"
    break;

  case 238: /* ReservedAsIdentifier: kFUNCTION  */
#line 917 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3542 "parser.tab.c"
    break;

  case 239: /* ReservedAsIdentifier: kIF  */
#line 918 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3548 "parser.tab.c"
    break;

  case 240: /* ReservedAsIdentifier: kIN  */
#line 919 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3554 "parser.tab.c"
    break;

  case 241: /* ReservedAsIdentifier: kINSTANCEOF  */
#line 920 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3560 "parser.tab.c"
    break;

  case 242: /* ReservedAsIdentifier: kNEW  */
#line 921 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3566 "parser.tab.c"
    break;

  case 243: /* ReservedAsIdentifier: kNULL  */
#line 922 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3572 "parser.tab.c"
    break;

  case 244: /* ReservedAsIdentifier: kRETURN  */
#line 923 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3578 "parser.tab.c"
    break;

  case 245: /* ReservedAsIdentifier: kSWITCH  */
#line 924 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3584 "parser.tab.c"
    break;

  case 246: /* ReservedAsIdentifier: kTHIS  */
#line 925 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3590 "parser.tab.c"
    break;

  case 247: /* ReservedAsIdentifier: kTHROW  */
#line 926 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3596 "parser.tab.c"
    break;

  case 248: /* ReservedAsIdentifier: kTRUE  */
#line 927 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3602 "parser.tab.c"
    break;

  case 249: /* ReservedAsIdentifier: kTRY  */
#line 928 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3608 "parser.tab.c"
    break;

  case 250: /* ReservedAsIdentifier: kTYPEOF  */
#line 929 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3614 "parser.tab.c"
    break;

  case 251: /* ReservedAsIdentifier: kVAR  */
#line 930 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3620 "parser.tab.c"
    break;

  case 252: /* ReservedAsIdentifier: kVOID  */
#line 931 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3626 "parser.tab.c"
    break;

  case 253: /* ReservedAsIdentifier: kWHILE  */
#line 932 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3632 "parser.tab.c"
    break;

  case 254: /* ReservedAsIdentifier: kWITH  */
#line 933 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3638 "parser.tab.c"
    break;

  case 255: /* ReservedAsIdentifier: ES5Keyword  */
#line 934 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3644 "parser.tab.c"
    break;

  case 256: /* ES5Keyword: kGET  */
#line 937 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3650 "parser.tab.c"
    break;

  case 257: /* ES5Keyword: kLET  */
#line 938 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3656 "parser.tab.c"
    break;

  case 258: /* ES5Keyword: kSET  */
#line 939 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.identifier) = (yyvsp[0].identifier); }
#line 3662 "parser.tab.c"
    break;

  case 259: /* Literal: kNULL  */
#line 943 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = new_null_literal(ctx); }
#line 3668 "parser.tab.c"
    break;

  case 260: /* Literal: BooleanLiteral  */
#line 944 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = (yyvsp[0].literal); }
#line 3674 "parser.tab.c"
    break;

  case 261: /* Literal: tNumericLiteral  */
#line 945 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = (yyvsp[0].literal); }
#line 3680 "parser.tab.c"
    break;

  case 262: /* Literal: tStringLiteral  */
#line 946 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = new_string_literal(ctx, (yyvsp[0].str)); }
#line 3686 "parser.tab.c"
    break;

  case 263: /* Literal: '/'  */
#line 947 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = parse_regexp(ctx);
                                  if(!(yyval.literal)) YYABORT; }
#line 3693 "parser.tab.c"
    break;

  case 264: /* Literal: kDIVEQ  */
#line 949 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = parse_regexp(ctx);
                                  if(!(yyval.literal)) YYABORT; }
#line 3700 "parser.tab.c"
    break;

  case 265: /* BooleanLiteral: kTRUE  */
#line 954 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = new_boolean_literal(ctx, VARIANT_TRUE); }
#line 3706 "parser.tab.c"
    break;

  case 266: /* BooleanLiteral: kFALSE  */
#line 955 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = new_boolean_literal(ctx, VARIANT_FALSE); }
#line 3712 "parser.tab.c"
    break;

  case 267: /* BooleanLiteral: tBooleanLiteral  */
#line 956 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { (yyval.literal) = (yyvsp[0].literal); }
#line 3718 "parser.tab.c"
    break;

  case 269: /* semicolon_opt: error  */
#line 960 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { if(!allow_auto_semicolon(ctx)) {YYABORT;} else { ctx->hres = S_OK; ctx->error_loc = -1; } }
#line 3724 "parser.tab.c"
    break;

  case 271: /* left_bracket: error  */
#line 964 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { set_error(ctx, (yyloc), JS_E_MISSING_LBRACKET); YYABORT; }
#line 3730 "parser.tab.c"
    break;

  case 273: /* right_bracket: error  */
#line 968 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { set_error(ctx, (yyloc), JS_E_MISSING_RBRACKET); YYABORT; }
#line 3736 "parser.tab.c"
    break;

  case 275: /* semicolon: error  */
#line 972 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"
                                { set_error(ctx,  (yyloc), JS_E_MISSING_SEMICOLON); YYABORT; }
#line 3742 "parser.tab.c"
    break;


#line 3746 "parser.tab.c"

      default: break;
    }
  /* User semantic actions sometimes alter yychar, and that requires
     that yytoken be updated with the new translation.  We take the
     approach of translating immediately before every use of yytoken.
     One alternative is translating here after every semantic action,
     but that translation would be missed if the semantic action invokes
     YYABORT, YYACCEPT, or YYERROR immediately after altering yychar or
     if it invokes YYBACKUP.  In the case of YYABORT or YYACCEPT, an
     incorrect destructor might then be invoked immediately.  In the
     case of YYERROR or YYBACKUP, subsequent parser actions might lead
     to an incorrect destructor call or verbose syntax error message
     before the lookahead is translated.  */
  YY_SYMBOL_PRINT ("-> $$ =", YY_CAST (yysymbol_kind_t, yyr1[yyn]), &yyval, &yyloc);

  YYPOPSTACK (yylen);
  yylen = 0;

  *++yyvsp = yyval;
  *++yylsp = yyloc;

  /* Now 'shift' the result of the reduction.  Determine what state
     that goes to, based on the state we popped back to and the rule
     number reduced by.  */
  {
    const int yylhs = yyr1[yyn] - YYNTOKENS;
    const int yyi = yypgoto[yylhs] + *yyssp;
    yystate = (0 <= yyi && yyi <= YYLAST && yycheck[yyi] == *yyssp
               ? yytable[yyi]
               : yydefgoto[yylhs]);
  }

  goto yynewstate;


/*--------------------------------------.
| yyerrlab -- here on detecting error.  |
`--------------------------------------*/
yyerrlab:
  /* Make sure we have latest lookahead translation.  See comments at
     user semantic actions for why this is necessary.  */
  yytoken = yychar == PARSER_EMPTY ? YYSYMBOL_YYEMPTY : YYTRANSLATE (yychar);
  /* If not already recovering from an error, report this error.  */
  if (!yyerrstatus)
    {
      ++yynerrs;
      yyerror (&yylloc, ctx, YY_("syntax error"));
    }

  yyerror_range[1] = yylloc;
  if (yyerrstatus == 3)
    {
      /* If just tried and failed to reuse lookahead token after an
         error, discard it.  */

      if (yychar <= PARSER_EOF)
        {
          /* Return failure if at end of input.  */
          if (yychar == PARSER_EOF)
            YYABORT;
        }
      else
        {
          yydestruct ("Error: discarding",
                      yytoken, &yylval, &yylloc, ctx);
          yychar = PARSER_EMPTY;
        }
    }

  /* Else will try to reuse lookahead token after shifting the error
     token.  */
  goto yyerrlab1;


/*---------------------------------------------------.
| yyerrorlab -- error raised explicitly by YYERROR.  |
`---------------------------------------------------*/
yyerrorlab:
  /* Pacify compilers when the user code never invokes YYERROR and the
     label yyerrorlab therefore never appears in user code.  */
  if (0)
    YYERROR;
  ++yynerrs;

  /* Do not reclaim the symbols of the rule whose action triggered
     this YYERROR.  */
  YYPOPSTACK (yylen);
  yylen = 0;
  YY_STACK_PRINT (yyss, yyssp);
  yystate = *yyssp;
  goto yyerrlab1;


/*-------------------------------------------------------------.
| yyerrlab1 -- common code for both syntax error and YYERROR.  |
`-------------------------------------------------------------*/
yyerrlab1:
  yyerrstatus = 3;      /* Each real token shifted decrements this.  */

  /* Pop stack until we find a state that shifts the error token.  */
  for (;;)
    {
      yyn = yypact[yystate];
      if (!yypact_value_is_default (yyn))
        {
          yyn += YYSYMBOL_YYerror;
          if (0 <= yyn && yyn <= YYLAST && yycheck[yyn] == YYSYMBOL_YYerror)
            {
              yyn = yytable[yyn];
              if (0 < yyn)
                break;
            }
        }

      /* Pop the current state because it cannot handle the error token.  */
      if (yyssp == yyss)
        YYABORT;

      yyerror_range[1] = *yylsp;
      yydestruct ("Error: popping",
                  YY_ACCESSING_SYMBOL (yystate), yyvsp, yylsp, ctx);
      YYPOPSTACK (1);
      yystate = *yyssp;
      YY_STACK_PRINT (yyss, yyssp);
    }

  YY_IGNORE_MAYBE_UNINITIALIZED_BEGIN
  *++yyvsp = yylval;
  YY_IGNORE_MAYBE_UNINITIALIZED_END

  yyerror_range[2] = yylloc;
  ++yylsp;
  YYLLOC_DEFAULT (*yylsp, yyerror_range, 2);

  /* Shift the error token.  */
  YY_SYMBOL_PRINT ("Shifting", YY_ACCESSING_SYMBOL (yyn), yyvsp, yylsp);

  yystate = yyn;
  goto yynewstate;


/*-------------------------------------.
| yyacceptlab -- YYACCEPT comes here.  |
`-------------------------------------*/
yyacceptlab:
  yyresult = 0;
  goto yyreturnlab;


/*-----------------------------------.
| yyabortlab -- YYABORT comes here.  |
`-----------------------------------*/
yyabortlab:
  yyresult = 1;
  goto yyreturnlab;


/*-----------------------------------------------------------.
| yyexhaustedlab -- YYNOMEM (memory exhaustion) comes here.  |
`-----------------------------------------------------------*/
yyexhaustedlab:
  yyerror (&yylloc, ctx, YY_("memory exhausted"));
  yyresult = 2;
  goto yyreturnlab;


/*----------------------------------------------------------.
| yyreturnlab -- parsing is finished, clean up and return.  |
`----------------------------------------------------------*/
yyreturnlab:
  if (yychar != PARSER_EMPTY)
    {
      /* Make sure we have latest lookahead translation.  See comments at
         user semantic actions for why this is necessary.  */
      yytoken = YYTRANSLATE (yychar);
      yydestruct ("Cleanup: discarding lookahead",
                  yytoken, &yylval, &yylloc, ctx);
    }
  /* Do not reclaim the symbols of the rule whose action triggered
     this YYABORT or YYACCEPT.  */
  YYPOPSTACK (yylen);
  YY_STACK_PRINT (yyss, yyssp);
  while (yyssp != yyss)
    {
      yydestruct ("Cleanup: popping",
                  YY_ACCESSING_SYMBOL (+*yyssp), yyvsp, yylsp, ctx);
      YYPOPSTACK (1);
    }
#ifndef yyoverflow
  if (yyss != yyssa)
    YYSTACK_FREE (yyss);
#endif

  return yyresult;
}

#line 974 "/home/dani/repos/PiXPSP1/third_party/wine/dlls/jscript/parser.y"


static BOOL allow_auto_semicolon(parser_ctx_t *ctx)
{
    return ctx->nl || ctx->ptr == ctx->end || *(ctx->ptr-1) == '}';
}

static void *new_statement(parser_ctx_t *ctx, statement_type_t type, size_t size, unsigned loc)
{
    statement_t *stat;

    stat = parser_alloc(ctx, size ? size : sizeof(*stat));
    if(!stat)
        return NULL;

    stat->type = type;
    stat->loc  = loc;
    stat->next = NULL;

    return stat;
}

static literal_t *new_string_literal(parser_ctx_t *ctx, jsstr_t *str)
{
    literal_t *ret = parser_alloc(ctx, sizeof(literal_t));

    ret->type = LT_STRING;
    ret->u.str = str;

    return ret;
}

static literal_t *new_null_literal(parser_ctx_t *ctx)
{
    literal_t *ret = parser_alloc(ctx, sizeof(literal_t));

    ret->type = LT_NULL;

    return ret;
}

static property_definition_t *new_property_definition(parser_ctx_t *ctx, property_definition_type_t type,
                                                      literal_t *name, expression_t *value)
{
    property_definition_t *ret = parser_alloc(ctx, sizeof(property_definition_t));

    ret->type = type;
    ret->name = name;
    ret->value = value;
    ret->next = NULL;

    return ret;
}

static property_list_t *new_property_list(parser_ctx_t *ctx, property_definition_t *prop)
{
    property_list_t *ret = parser_alloc_tmp(ctx, sizeof(property_list_t));
    ret->head = ret->tail = prop;
    return ret;
}

static property_list_t *property_list_add(parser_ctx_t *ctx, property_list_t *list, property_definition_t *prop)
{
    list->tail = list->tail->next = prop;
    return list;
}

static array_element_t *new_array_element(parser_ctx_t *ctx, int elision, expression_t *expr)
{
    array_element_t *ret = parser_alloc(ctx, sizeof(array_element_t));

    ret->elision = elision;
    ret->expr = expr;
    ret->next = NULL;

    return ret;
}

static element_list_t *new_element_list(parser_ctx_t *ctx, int elision, expression_t *expr)
{
    element_list_t *ret = parser_alloc_tmp(ctx, sizeof(element_list_t));

    ret->head = ret->tail = new_array_element(ctx, elision, expr);

    return ret;
}

static element_list_t *element_list_add(parser_ctx_t *ctx, element_list_t *list, int elision, expression_t *expr)
{
    list->tail = list->tail->next = new_array_element(ctx, elision, expr);

    return list;
}

static argument_t *new_argument(parser_ctx_t *ctx, expression_t *expr)
{
    argument_t *ret = parser_alloc(ctx, sizeof(argument_t));

    ret->expr = expr;
    ret->next = NULL;

    return ret;
}

static argument_list_t *new_argument_list(parser_ctx_t *ctx, expression_t *expr)
{
    argument_list_t *ret = parser_alloc_tmp(ctx, sizeof(argument_list_t));

    ret->head = ret->tail = new_argument(ctx, expr);

    return ret;
}

static argument_list_t *argument_list_add(parser_ctx_t *ctx, argument_list_t *list, expression_t *expr)
{
    list->tail = list->tail->next = new_argument(ctx, expr);

    return list;
}

static catch_block_t *new_catch_block(parser_ctx_t *ctx, const WCHAR *identifier, statement_t *statement)
{
    catch_block_t *ret = parser_alloc(ctx, sizeof(catch_block_t));

    ret->identifier = identifier;
    ret->statement = statement;

    return ret;
}

static case_clausule_t *new_case_clausule(parser_ctx_t *ctx, unsigned loc, expression_t *expr, statement_list_t *stat_list)
{
    case_clausule_t *ret = parser_alloc(ctx, sizeof(case_clausule_t));

    ret->expr = expr;
    ret->stat = stat_list ? stat_list->head : NULL;
    ret->loc = loc;
    ret->next = NULL;

    return ret;
}

static case_list_t *new_case_list(parser_ctx_t *ctx, case_clausule_t *case_clausule)
{
    case_list_t *ret = parser_alloc_tmp(ctx, sizeof(case_list_t));

    ret->head = ret->tail = case_clausule;

    return ret;
}

static case_list_t *case_list_add(parser_ctx_t *ctx, case_list_t *list, case_clausule_t *case_clausule)
{
    list->tail = list->tail->next = case_clausule;

    return list;
}

static case_clausule_t *new_case_block(parser_ctx_t *ctx, case_list_t *case_list1,
        case_clausule_t *default_clausule, case_list_t *case_list2)
{
    case_clausule_t *ret = NULL, *iter = NULL, *iter2;
    statement_t *stat = NULL;

    if(case_list1) {
        ret = case_list1->head;
        iter = case_list1->tail;
    }

    if(default_clausule) {
        if(ret)
            iter = iter->next = default_clausule;
        else
            ret = iter = default_clausule;
    }

    if(case_list2) {
        if(ret)
            iter->next = case_list2->head;
        else
            ret = case_list2->head;
    }

    if(!ret)
        return NULL;

    for(iter = ret; iter; iter = iter->next) {
        for(iter2 = iter; iter2 && !iter2->stat; iter2 = iter2->next);
        if(!iter2)
            break;

        while(iter != iter2) {
            iter->stat = iter2->stat;
            iter = iter->next;
        }

        if(stat) {
            while(stat->next)
                stat = stat->next;
            stat->next = iter->stat;
        }else {
            stat = iter->stat;
        }
    }

    return ret;
}

static statement_t *new_block_statement(parser_ctx_t *ctx, unsigned loc, statement_list_t *list)
{
    block_statement_t *ret;

    ret = new_statement(ctx, STAT_BLOCK, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->scope_index = 0;
    ret->stat_list = list ? list->head : NULL;

    return &ret->stat;
}

static variable_declaration_t *new_variable_declaration(parser_ctx_t *ctx, const WCHAR *identifier, expression_t *expr)
{
    variable_declaration_t *ret = parser_alloc(ctx, sizeof(variable_declaration_t));

    ret->identifier = identifier;
    ret->expr = expr;
    ret->next = NULL;
    ret->global_next = NULL;
    ret->block_scope = FALSE;
    ret->constant = FALSE;

    return ret;
}

static variable_list_t *new_variable_list(parser_ctx_t *ctx, variable_declaration_t *decl)
{
    variable_list_t *ret = parser_alloc_tmp(ctx, sizeof(variable_list_t));

    ret->head = ret->tail = decl;

    return ret;
}

static variable_list_t *variable_list_add(parser_ctx_t *ctx, variable_list_t *list, variable_declaration_t *decl)
{
    list->tail = list->tail->next = decl;

    return list;
}

static statement_t *new_var_statement(parser_ctx_t *ctx, BOOL block_scope, BOOL constant, unsigned loc,
        variable_list_t *variable_list)
{
    variable_declaration_t *var;
    var_statement_t *ret;

    ret = new_statement(ctx, STAT_VAR, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->variable_list = variable_list->head;
    for (var = ret->variable_list; var; var = var->next)
    {
        var->block_scope = block_scope;
        var->constant = constant;
    }

    return &ret->stat;
}

static statement_t *new_expression_statement(parser_ctx_t *ctx, unsigned loc, expression_t *expr)
{
    expression_statement_t *ret;

    ret = new_statement(ctx, STAT_EXPR, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->expr = expr;

    return &ret->stat;
}

static statement_t *new_if_statement(parser_ctx_t *ctx, unsigned loc, expression_t *expr,
                                     statement_t *if_stat, statement_t *else_stat)
{
    if_statement_t *ret;

    ret = new_statement(ctx, STAT_IF, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->expr = expr;
    ret->if_stat = if_stat;
    ret->else_stat = else_stat;

    return &ret->stat;
}

static statement_t *new_while_statement(parser_ctx_t *ctx, unsigned loc, BOOL dowhile, expression_t *expr, statement_t *stat)
{
    while_statement_t *ret;

    ret = new_statement(ctx, STAT_WHILE, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->do_while = dowhile;
    ret->expr = expr;
    ret->statement = stat;

    return &ret->stat;
}

static statement_t *new_for_statement(parser_ctx_t *ctx, unsigned loc, variable_declaration_t *variable_list, expression_t *begin_expr,
        expression_t *expr, unsigned expr_loc, expression_t *end_expr, unsigned end_loc, statement_t *statement)
{
    for_statement_t *ret;

    ret = new_statement(ctx, STAT_FOR, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->variable_list = variable_list;
    ret->begin_expr = begin_expr;
    ret->expr = expr;
    ret->expr_loc = expr_loc;
    ret->end_expr = end_expr;
    ret->end_loc = end_loc;
    ret->statement = statement;
    ret->scope_index = 0;

    return &ret->stat;
}

static statement_t *new_forin_statement(parser_ctx_t *ctx, unsigned loc, variable_declaration_t *variable, expression_t *expr,
        expression_t *in_expr, statement_t *statement)
{
    forin_statement_t *ret;

    ret = new_statement(ctx, STAT_FORIN, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->variable = variable;
    ret->expr = expr;
    ret->in_expr = in_expr;
    ret->statement = statement;

    return &ret->stat;
}

static statement_t *new_continue_statement(parser_ctx_t *ctx, unsigned loc, const WCHAR *identifier)
{
    branch_statement_t *ret;

    ret = new_statement(ctx, STAT_CONTINUE, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->identifier = identifier;

    return &ret->stat;
}

static statement_t *new_break_statement(parser_ctx_t *ctx, unsigned loc, const WCHAR *identifier)
{
    branch_statement_t *ret;

    ret = new_statement(ctx, STAT_BREAK, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->identifier = identifier;

    return &ret->stat;
}

static statement_t *new_return_statement(parser_ctx_t *ctx, unsigned loc, expression_t *expr)
{
    expression_statement_t *ret;

    ret = new_statement(ctx, STAT_RETURN, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->expr = expr;

    return &ret->stat;
}

static statement_t *new_with_statement(parser_ctx_t *ctx, unsigned loc, expression_t *expr, statement_t *statement)
{
    with_statement_t *ret;

    ret = new_statement(ctx, STAT_WITH, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->expr = expr;
    ret->statement = statement;

    return &ret->stat;
}

static statement_t *new_labelled_statement(parser_ctx_t *ctx, unsigned loc, const WCHAR *identifier, statement_t *statement)
{
    labelled_statement_t *ret;

    ret = new_statement(ctx, STAT_LABEL, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->identifier = identifier;
    ret->statement = statement;

    return &ret->stat;
}

static statement_t *new_switch_statement(parser_ctx_t *ctx, unsigned loc, expression_t *expr, case_clausule_t *case_list)
{
    switch_statement_t *ret;

    ret = new_statement(ctx, STAT_SWITCH, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->expr = expr;
    ret->case_list = case_list;

    return &ret->stat;
}

static statement_t *new_throw_statement(parser_ctx_t *ctx, unsigned loc, expression_t *expr)
{
    expression_statement_t *ret;

    ret = new_statement(ctx, STAT_THROW, sizeof(*ret), loc);
    if(!ret)
        return NULL;

    ret->expr = expr;

    return &ret->stat;
}

static statement_t *new_try_statement(parser_ctx_t *ctx, statement_t *try_statement,
        catch_block_t *catch_block, statement_t *finally_statement, unsigned finally_loc)
{
    try_statement_t *ret;

    ret = new_statement(ctx, STAT_TRY, sizeof(*ret), try_statement->loc);
    if(!ret)
        return NULL;

    ret->try_statement = try_statement;
    ret->catch_block = catch_block;
    ret->finally_statement = finally_statement;
    ret->finally_loc = finally_loc;

    return &ret->stat;
}

static parameter_t *new_parameter(parser_ctx_t *ctx, const WCHAR *identifier)
{
    parameter_t *ret = parser_alloc(ctx, sizeof(parameter_t));

    ret->identifier = identifier;
    ret->next = NULL;

    return ret;
}

static parameter_list_t *new_parameter_list(parser_ctx_t *ctx, const WCHAR *identifier)
{
    parameter_list_t *ret = parser_alloc_tmp(ctx, sizeof(parameter_list_t));

    ret->head = ret->tail = new_parameter(ctx, identifier);

    return ret;
}

static parameter_list_t *parameter_list_add(parser_ctx_t *ctx, parameter_list_t *list, const WCHAR *identifier)
{
    list->tail = list->tail->next = new_parameter(ctx, identifier);

    return list;
}

static expression_t *new_function_expression(parser_ctx_t *ctx, const WCHAR *identifier, parameter_list_t *parameter_list,
    statement_list_t *statement_list, const WCHAR *event_target, const WCHAR *src_str, DWORD src_len)
{
    function_expression_t *ret = new_expression(ctx, EXPR_FUNC, sizeof(*ret));

    ret->identifier = identifier;
    ret->parameter_list = parameter_list ? parameter_list->head : NULL;
    ret->statement_list = statement_list ? statement_list->head : NULL;
    ret->event_target = event_target;
    ret->member_target = FALSE;
    ret->src_str = src_str;
    ret->src_len = src_len;
    ret->is_statement = FALSE;
    ret->scope_index = 0;
    ret->next = NULL;

    return &ret->expr;
}

static void *new_expression(parser_ctx_t *ctx, expression_type_t type, size_t size)
{
    expression_t *ret = parser_alloc(ctx, size ? size : sizeof(*ret));

    ret->type = type;

    return ret;
}

static expression_t *new_binary_expression(parser_ctx_t *ctx, expression_type_t type,
       expression_t *expression1, expression_t *expression2)
{
    binary_expression_t *ret = new_expression(ctx, type, sizeof(*ret));

    ret->expression1 = expression1;
    ret->expression2 = expression2;

    return &ret->expr;
}

static expression_t *new_unary_expression(parser_ctx_t *ctx, expression_type_t type, expression_t *expression)
{
    unary_expression_t *ret = new_expression(ctx, type, sizeof(*ret));

    ret->expression = expression;

    return &ret->expr;
}

static expression_t *new_conditional_expression(parser_ctx_t *ctx, expression_t *expression,
       expression_t *true_expression, expression_t *false_expression)
{
    conditional_expression_t *ret = new_expression(ctx, EXPR_COND, sizeof(*ret));

    ret->expression = expression;
    ret->true_expression = true_expression;
    ret->false_expression = false_expression;

    return &ret->expr;
}

static expression_t *new_member_expression(parser_ctx_t *ctx, expression_t *expression, const WCHAR *identifier)
{
    member_expression_t *ret = new_expression(ctx, EXPR_MEMBER, sizeof(*ret));

    ret->expression = expression;
    ret->identifier = identifier;

    return &ret->expr;
}

static expression_t *new_new_expression(parser_ctx_t *ctx, expression_t *expression, argument_list_t *argument_list)
{
    call_expression_t *ret = new_expression(ctx, EXPR_NEW, sizeof(*ret));

    ret->expression = expression;
    ret->argument_list = argument_list ? argument_list->head : NULL;

    return &ret->expr;
}

static expression_t *new_call_expression(parser_ctx_t *ctx, expression_t *expression, argument_list_t *argument_list)
{
    call_expression_t *ret = new_expression(ctx, EXPR_CALL, sizeof(*ret));

    ret->expression = expression;
    ret->argument_list = argument_list ? argument_list->head : NULL;

    return &ret->expr;
}

static int parser_error(unsigned *loc, parser_ctx_t *ctx, const char *str)
{
    if(ctx->error_loc == -1)
        ctx->error_loc = *loc;
    if(ctx->hres == S_OK)
        ctx->hres = JS_E_SYNTAX;
    return 0;
}

static void set_error(parser_ctx_t *ctx, unsigned loc, HRESULT error)
{
    ctx->hres = error;
    ctx->error_loc = loc;
}

static BOOL explicit_error(parser_ctx_t *ctx, void *obj, WCHAR next)
{
    if(obj || *(ctx->ptr-1)==next) return TRUE;

    set_error(ctx, ctx->ptr - ctx->begin /* FIXME */, JS_E_SYNTAX);
    return FALSE;
}


static expression_t *new_identifier_expression(parser_ctx_t *ctx, const WCHAR *identifier)
{
    identifier_expression_t *ret = new_expression(ctx, EXPR_IDENT, sizeof(*ret));

    ret->identifier = identifier;

    return &ret->expr;
}

static expression_t *new_array_literal_expression(parser_ctx_t *ctx, element_list_t *element_list, int length)
{
    array_literal_expression_t *ret = new_expression(ctx, EXPR_ARRAYLIT, sizeof(*ret));

    ret->element_list = element_list ? element_list->head : NULL;
    ret->length = length;

    return &ret->expr;
}

static expression_t *new_prop_and_value_expression(parser_ctx_t *ctx, property_list_t *property_list)
{
    property_value_expression_t *ret = new_expression(ctx, EXPR_PROPVAL, sizeof(*ret));

    ret->property_list = property_list ? property_list->head : NULL;

    return &ret->expr;
}

static expression_t *new_literal_expression(parser_ctx_t *ctx, literal_t *literal)
{
    literal_expression_t *ret = new_expression(ctx, EXPR_LITERAL, sizeof(*ret));

    ret->literal = literal;

    return &ret->expr;
}

static statement_list_t *new_statement_list(parser_ctx_t *ctx, statement_t *statement)
{
    statement_list_t *ret =  parser_alloc_tmp(ctx, sizeof(statement_list_t));

    ret->head = ret->tail = statement;

    return ret;
}

static statement_list_t *statement_list_add(statement_list_t *list, statement_t *statement)
{
    list->tail = list->tail->next = statement;

    return list;
}

void parser_release(parser_ctx_t *ctx)
{
    script_release(ctx->script);
    heap_pool_free(&ctx->heap);
    free(ctx);
}

HRESULT script_parse(script_ctx_t *ctx, struct _compiler_ctx_t *compiler, bytecode_t *code, const WCHAR *delimiter, BOOL from_eval,
        parser_ctx_t **ret)
{
    parser_ctx_t *parser_ctx;
    heap_pool_t *mark;
    HRESULT hres;

    parser_ctx = calloc(1, sizeof(parser_ctx_t));
    if(!parser_ctx)
        return E_OUTOFMEMORY;

    parser_ctx->error_loc = -1;
    parser_ctx->is_html = delimiter && !wcsicmp(delimiter, L"</script>");

    parser_ctx->begin = parser_ctx->ptr = code->source;
    parser_ctx->end = parser_ctx->begin + lstrlenW(parser_ctx->begin);

    script_addref(ctx);
    parser_ctx->script = ctx;

    mark = heap_pool_mark(&ctx->tmp_heap);
    heap_pool_init(&parser_ctx->heap);

    parser_ctx->compiler = compiler;
    parser_parse(parser_ctx);
    parser_ctx->compiler = NULL;

    heap_pool_clear(mark);
    hres = parser_ctx->hres;
    if(FAILED(hres)) {
        unsigned int error_loc = parser_ctx->error_loc == -1 ? 0 : parser_ctx->error_loc;
        const WCHAR *line_start = code->source + error_loc, *line_end = line_start;
        jsstr_t *line_str;

        while(line_start > code->source && line_start[-1] != '\n')
            line_start--;
        while(*line_end && *line_end != '\n')
            line_end++;
        line_str = jsstr_alloc_len(line_start, line_end - line_start);

        WARN("parser failed around %s in line %s\n",
             debugstr_w(parser_ctx->begin+20 > parser_ctx->ptr ? parser_ctx->begin : parser_ctx->ptr-20),
             debugstr_jsstr(line_str));

        throw_error(ctx, hres, NULL);
        set_error_location(ctx->ei, code, error_loc, IDS_COMPILATION_ERROR, line_str);
        parser_release(parser_ctx);
        if(line_str)
            jsstr_release(line_str);
        return DISP_E_EXCEPTION;
    }

    *ret = parser_ctx;
    return S_OK;
}
