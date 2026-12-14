#ifndef LUNARIA_H
#define LUNARIA_H

#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <deque>
#include <memory>
#include <cassert>
#include <list>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <stack>
#include <format>
#include <filesystem>
#include <bit>      // std::has_single_bit
#include <concepts> // std::integral
#include <array>

//---------------------------
//Lunaria Utility
namespace Lunaria {
  enum class TypeKind {
    INT,
    CHAR,
    SHORT,
    LONG,
    VOID,
    PTR,
    ARRAY,
    STRUCT,
  };

  struct Type;
  using TypePtr = std::shared_ptr<Type>;
  //TypePtr Type::clone() const;
  struct Member;
  using MemberPtr = std::shared_ptr<Member>;
  
  struct Member{
    TypePtr type;
    std::string name;
    int offset;

    MemberPtr clone() const {
      auto new_node = std::make_shared<Member>(*this);
      //if(this->type) new_node->type = this->type->clone();
      return new_node;
    }
  };

  struct Type {
    TypeKind kind;
    TypePtr base;
    int size;
    int align;
    int array_size;
    bool is_incomplete; //whether index is omitted
    std::list<MemberPtr> member; //struct
    
    Type(){}
    Type(TypeKind k, int sz, int al)
      : kind(k), base(nullptr), size(sz), align(al),
	array_size(0), is_incomplete(false){}
    Type(TypeKind k, const TypePtr& bs, int sz, int al)
      : kind(k), base(bs), size(sz), align(al),
	array_size(0), is_incomplete(false){}

    TypePtr clone() const {
      auto new_node = std::make_shared<Type>(*this);
      if(this->base) new_node->base = this->base->clone();

      new_node->member.clear();
      for(const auto& m: this->member){
	new_node->member.push_back(m ? m->clone() : nullptr);
      }
      return new_node;
    }
  };

  extern TypePtr int_type;
  extern TypePtr char_type;
  extern TypePtr short_type;
  extern TypePtr long_type;
  extern TypePtr void_type;
  bool is_integer(const TypePtr& type);
  TypePtr pointer_to(const TypePtr&);
  int align_to(int n, int align);
  TypePtr array_of(const TypePtr&, int size);
  TypePtr struct_type();

  struct Initializer {
    int size;
    long val;

    //reference to other global variable
    std::string label;
    long addend;

    Initializer(int sz, long v)
      : size(sz), val(v), label(""), addend(0)
    {}
    Initializer(const std::string& _label, long _addend)
      : size(0), val(0), label(_label), addend(_addend)
    {}
    std::unique_ptr<Initializer> clone() const {
      return std::make_unique<Initializer>(*this);
    }
  };
  using InitializerPtr = std::unique_ptr<Initializer>;
  
  struct Var {
    int id;
    std::string name;
    int offset; //for local variable
    TypePtr type;
    bool isLocal;
    bool isLiteral;
    std::string literal; //for global variable
    std::vector<InitializerPtr> initializer;
    Var(const std::string& _name, const TypePtr& _type, bool _isLocal)
      : id(0), name(_name), offset(0),
	type(_type), isLocal(_isLocal), isLiteral(false),
	literal(""), initializer()
    {}

    Var(const Var& other){
      if(other.type) this->type = other.type->clone();
      this->initializer.clear();
      this->initializer.reserve(other.initializer.size());
      for(const auto& i: other.initializer){
	this->initializer.push_back(i ? i->clone() : nullptr);
      }
    }

    std::shared_ptr<Var> clone() const {
      auto new_node = std::make_shared<Var>(*this);
      if(this->type) new_node->type = this->type->clone();

      new_node->initializer.clear();
      new_node->initializer.reserve(this->initializer.size());
      for(const auto& i: this->initializer){
	new_node->initializer.push_back(i ? std::move(i->clone()) : nullptr);
      }
      
      return new_node;
    }
  };
  using VarPtr = std::shared_ptr<Var>;

  struct VarSharedPtrHash {
    size_t operator()(const VarPtr& p) const {
        if (!p) return 0; 
        return std::hash<int>{}(p->id);
    }
};
  
  struct VarSharedPtrEqual {
    bool operator()(const VarPtr& a, const VarPtr& b) const {
        if (!a && !b) return true;
        if (!a || !b) return false;
        return a->id == b->id;
    }
  };

  bool is_int32(int64_t v);
  TypePtr get_larger_type(const TypePtr& t1, const TypePtr& t2);
} //namespace Lunaria

#include "slcc.hpp"

//---------------------------
//HIR
namespace Lunaria::LIR {
    struct BasicBlock;
  }

namespace Lunaria::HIR {
  enum class HirKind {
    HIR_IMM,
    HIR_ADD,
    HIR_SUB,
    HIR_MUL,
    HIR_DIV,
    HIR_REM,
    HIR_LT, //<
    HIR_LE, //<=
    HIR_EQ, //==
    HIR_NE, //!=
    HIR_ASSIGN, //=
    HIR_VAR, //local or global variable
    HIR_RETURN,
    HIR_IF, //if
    HIR_WHILE, //while
    HIR_DO_WHILE, //do-while
    HIR_FOR, //for
    HIR_BREAK, //break
    HIR_CONTINUE, //continue
    HIR_SWITCH, //switch
    HIR_CASE, //case
    HIR_DEFAULT, //default
    HIR_BLOCK, //{}
    HIR_FUNCALL, //function call
    HIR_DEREF, //*
    HIR_ADDR, //&
    HIR_PTR_ADD,
    HIR_PTR_SUB,
    HIR_PTR_DIFF,
    HIR_SUBSCRIPTED,
    HIR_PRE_INC, //++i
    HIR_PRE_DEC, //--i
    HIR_POST_INC, //i++
    HIR_POST_DEC, //i--
    HIR_LOGOR, //||
    HIR_LOGAND, //&&
    HIR_NOT, //!
    HIR_SHL, //<< logical
    HIR_SHR, //>> logical
    HIR_SAR, //>> arith
    HIR_ADD_ASSIGN, //+=
    HIR_SUB_ASSIGN, //-=
    HIR_MUL_ASSIGN, //*=
    HIR_DIV_ASSIGN, // /=
    HIR_BITOR, //|
    HIR_BITXOR, //^
    HIR_BITAND, //&
    HIR_BITNOT, //~
    HIR_CONDITIONAL, //? :
    HIR_MEMBER, //.
    HIR_CAST,
    HIR_NULL,
  };

  struct HirNode;
  using HirNodePtr = std::shared_ptr<HirNode>;
  struct Function;
  using FunctionPtr = std::unique_ptr<Function>;
  struct Program;
  using ProgramPtr = std::unique_ptr<Program>;
  
  struct HirNode {
    HirKind kind;
    HirNodePtr lhs;
    HirNodePtr rhs;
    long long val;
    
    VarPtr var;
    
    HirNodePtr cond; //if,while,for
    HirNodePtr then; //if,while,for
    HirNodePtr els; //if
    HirNodePtr init; //for
    HirNodePtr inc; //for
    
    //break and continue
    //HirNodePtr target; 
    std::shared_ptr<LIR::BasicBlock> _break;
    std::shared_ptr<LIR::BasicBlock> _continue;
    int ast_id;               //used for break, continue, and switch
    int target_ast_id;        //used for break and continue
    //int target_switch_ast_id; //used for switch
    
    std::vector<HirNodePtr> cases;
    HirNodePtr _default;
    std::shared_ptr<LIR::BasicBlock> _case_bb;
    
    std::list<HirNodePtr> body;
    
    std::string funcName; //function name
    std::list<HirNodePtr> args;
    
    TypePtr type;
    MemberPtr member;

    HirNode(): kind(HirKind::HIR_NULL),
	       lhs(nullptr), rhs(nullptr), val(-1),
	       var(nullptr),
	       cond(nullptr), then(nullptr), els(nullptr),
	       init(nullptr), inc(nullptr),
	       /*target(nullptr),*/ _break(nullptr), _continue(nullptr),
	       ast_id(-1), target_ast_id(-1), /*target_switch_ast_id(-1),*/
	       cases({}), _default(nullptr), _case_bb(nullptr),
	       body({}),
	       funcName(""), args({}),
	       type(nullptr), member(nullptr)
    {}

    HirNodePtr clone() const {
      auto new_node = std::make_shared<HirNode>(*this);

      if(this->lhs)    new_node->lhs    = this->lhs->clone();
      if(this->rhs)    new_node->rhs    = this->rhs->clone();
      if(this->var)    new_node->var    = this->var->clone();
      if(this->cond)   new_node->cond   = this->cond->clone();
      if(this->then)   new_node->then   = this->then->clone();
      if(this->els)    new_node->els    = this->els->clone();
      if(this->init)   new_node->init   = this->init->clone();
      if(this->inc)    new_node->inc    = this->inc->clone();
      //if(this->target) new_node->target = this->target->clone();
      //if(this->_break) new_node->_break = this->_break->clone();
      //if(this->_continue) new_node->_continue = this->_continue->clone();
      
      new_node->cases.clear();
      new_node->cases.reserve(this->cases.size());
      for(const auto& c: this->cases){
	new_node->cases.push_back(c ? c->clone() : nullptr);
      }

      if(this->_default) new_node->_default = this->_default->clone();
      //if(this->_case_bb) new_node->_case_bb = this->_case_bb->clone();
      
      new_node->body.clear();
      for(const auto& b: this->body){
	new_node->body.push_back(b ? b->clone() : nullptr);
      }

      new_node->args.clear();
      for(const auto& arg: this->args){
	new_node->args.push_back(arg ? arg->clone() : nullptr);	
      }

      if(this->type) new_node->type = this->type->clone();
      if(this->member) new_node->member = this->member->clone();

      return new_node;
    }
  };

  inline std::unordered_map<int, HirNodePtr> map_astID2hirNode = {};
  
  struct Function {
    std::string name;
    std::list<std::shared_ptr<Var>> params;
    std::list<HirNodePtr> body;
    //std::unordered_map<std::string, std::shared_ptr<Lunaria::Var>> localVars;
    std::unordered_set<std::shared_ptr<Var>, VarSharedPtrHash, VarSharedPtrEqual> localVars;
  };

  struct Program {
    std::list<FunctionPtr> fns;
    //std::unordered_map<std::string, std::shared_ptr<Lunaria::Var>> globalVars;
    std::unordered_set<std::shared_ptr<Var>, VarSharedPtrHash, VarSharedPtrEqual> globalVars;
  };

  HirNodePtr new_node(HirKind kind, int ast_id = -1);
  HirNodePtr new_binary(HirKind kind,
			HirNodePtr& lhs,
			HirNodePtr& rhs);
  HirNodePtr new_num(long long i);
  HirNodePtr new_var_node(const std::shared_ptr<Lunaria::Var>& var);
  HirNodePtr new_add(HirNodePtr& lhs,
		     HirNodePtr& rhs);
  HirNodePtr new_sub(HirNodePtr& lhs,
		     HirNodePtr& rhs);
  ProgramPtr generateHirNode(const std::unique_ptr<Selene::Parser::Program>&);
  void add_type(HirNodePtr& node);

  namespace Optimizer {
    void optimize(ProgramPtr& prog, bool opt);
  } //namespace Optimizer
  
} //namespace Lunaria::HIR
//---------------------------
//LIR
//namespace myLIR {
namespace Lunaria::LIR {
enum class LirKind {
  LIR_REG,
  LIR_MOV,
  LIR_IMM,
  LIR_ADD,
  LIR_SUB,
  LIR_MUL,
  LIR_MULHIGH,
  LIR_MAD,
  LIR_DIV,
  LIR_REM,
  LIR_LT, //<
  LIR_LE, //<=
  LIR_EQ, //==
  LIR_NE, //!=
  LIR_LVAR,
  LIR_LOAD,
  LIR_LOAD_SPILL,
  LIR_LOAD_STACK,
  LIR_LOAD_LABEL,
  LIR_STORE,
  LIR_STORE_SPILL,  
  LIR_STORE_ARG,
  LIR_STORE_STACK,
  LIR_STORE_LABEL,
  LIR_RETURN,
  LIR_BR, //branch
  LIR_JMP, //jump
  LIR_FUNCALL,
  LIR_PTR_ADD,
  LIR_PTR_SUB,
  LIR_PTR_DIFF,
  LIR_LABEL_ADDR, //for global variable
  LIR_SHL, //<< logical
  LIR_SHR, //>> logical
  LIR_SAR, //>> arith
  LIR_BITOR, //|
  LIR_BITXOR, //^
  LIR_BITAND, //&
  LIR_CAST,
  LIR_NULL,
};

  struct LirNode;
  using LirNodePtr = std::shared_ptr<LirNode>;
  using ConstLirNodePtr = std::shared_ptr<const LirNode>;

  using BasicBlockPtr = std::shared_ptr<BasicBlock>;
  using ConstBasicBlockPtr = std::shared_ptr<const BasicBlock>;
  
  struct BasicBlock {
    int label;
    static inline int next_label = 0;
    std::list<LirNodePtr> insts;
    std::list<BasicBlockPtr> pred;
    std::list<BasicBlockPtr> succ;
    LirNodePtr param;
    
    bool is_start_node; //label -> -1
    bool is_end_node;   //label -> -2

    BasicBlock(): label(next_label++), insts({}),
		  pred({}), succ({}), param(nullptr),
		  is_start_node(false), is_end_node(false)
    {}

    BasicBlockPtr clone() const;
  };
  
  struct LirNode {
  public:
    LirKind opcode; //d = a <opcode> b
    LirNodePtr d; //destination operand
    LirNodePtr a; //left source operand
    LirNodePtr b; //right source operand
    int64_t imm;
    int scale;
    
    int vn; //virtual register number
    int rn; //real register number
    int def;
    int lastUse;
    bool spill;
    bool is_fixed_reg;
    int frn; //fixed register number
    int offset; //used for spilled registers
    
    std::shared_ptr<Var> lvar;
    std::string name; //for global variable
    
    BasicBlockPtr bb1;
    BasicBlockPtr bb2;
    LirNodePtr bbarg;
    
    std::string funcName;
    std::vector<LirNodePtr> args;
    
    int type_size;
    int type_base_size;
    
    LirNode(): opcode(LirKind::LIR_NULL), d(nullptr),
	       a(nullptr), b(nullptr), imm(-1), scale(0),
	       vn(-1), rn(-1), def(0), lastUse(0), spill(false),
	       is_fixed_reg(false), frn(-1), offset(0),
	       lvar(nullptr), name(""),
	       bb1(nullptr), bb2(nullptr), bbarg(nullptr),
	       funcName(""), args({}),
	       type_size(0), type_base_size(0)
    {}
    std::vector<LirNodePtr> Defs() const;
    std::vector<LirNodePtr> Uses() const;

    LirNodePtr clone() const {
      // 1. デフォルトのコピーコンストラクタで全フィールドを浅いコピー（値コピー）
      auto new_node = std::make_shared<LirNode>(*this);
      
      // 2. オペランドとなる LirNodePtr を再帰的にディープコピー
      if(this->d)     new_node->d     = this->d->clone();
      if(this->a)     new_node->a     = this->a->clone();
      if(this->b)     new_node->b     = this->b->clone();
      if(this->bbarg) new_node->bbarg = this->bbarg->clone();
      
      // 3. 引数リスト (args) の各要素を再帰的にディープコピー
      new_node->args.clear();
      new_node->args.reserve(this->args.size());
      for(const auto& arg : this->args){
        new_node->args.push_back(arg ? arg->clone() : nullptr);
      }
      
      /* 
       * ※以下のフィールドはステップ1のコピーのまま（参照共有・値保持）にする：
       * - lvar (std::shared_ptr<Var>): 変数定義自体は同じものを指すため
       * - bb1, bb2 (BasicBlockPtr): ブロック構造は共有するため
       * - opcode, imm, vn, rn などの基本型
       */
      
      return new_node;
    }
  };

  inline BasicBlockPtr BasicBlock::clone() const {
    auto new_node = std::make_shared<BasicBlock>(*this);
    
    new_node->insts.clear();
    for(const auto& i: this->insts){
      new_node->insts.push_back(i ? i->clone() : nullptr);
    }
    
    new_node->pred.clear();
    for(const auto& p: this->pred){
      new_node->pred.push_back(p ? p->clone() : nullptr);
    }
    
    new_node->succ.clear();
    for(const auto& s: this->succ){
      new_node->succ.push_back(s ? s->clone() : nullptr);
    }
    
    if(this->param) new_node->param = this->param->clone();
    return new_node;
  }
  
  struct Function {
    std::string name;
    std::list<std::shared_ptr<Var>> params;
    std::unordered_set<std::shared_ptr<Var>, VarSharedPtrHash, VarSharedPtrEqual> localVars;
    int stackSize;
    std::list<BasicBlockPtr> bbs;
    BasicBlockPtr start_node;
    BasicBlockPtr end_node;
    int max_reg_pressure;
    std::list<LirNodePtr> spilled_reg;

    std::list<BasicBlockPtr> get_topological_sort();
    std::list<BasicBlockPtr> get_reverse_topological_sort();

  private:
    std::list<BasicBlockPtr> topo_order;
    std::list<BasicBlockPtr> reverse_topo_order;
    void calc_topological_sort();
    void calc_reverse_topological_sort();
    void depth_first_search(const BasicBlockPtr& bb,
			    std::list<BasicBlockPtr>& order,
			    std::unordered_set<int>& mark);
    void depth_first_search_reverse(const BasicBlockPtr& bb,
				    std::list<BasicBlockPtr>& order,
				    std::unordered_set<int>& mark);
  };
  using FunctionPtr = std::shared_ptr<Function>;
  using ConstFunctionPtr = std::shared_ptr<const Function>;

  struct Program {
    std::list<FunctionPtr> fns;
    std::unordered_set<std::shared_ptr<Var>, VarSharedPtrHash, VarSharedPtrEqual> globalVars;
    std::unordered_map<std::string, int> funcname_to_reg_pressure;
  };
  using ProgramPtr = std::unique_ptr<Program>;
  using ConstProgramPtr = std::unique_ptr<const Program>;

  LirNodePtr new_reg(const std::string& varName = "", int type_size = 0);
  std::unique_ptr<Program>
  generateLirNode(const std::unique_ptr<HIR::Program>&);
  std::string print_lir(const ConstLirNodePtr& i, bool is_cfg_mode);
  void dumpLIR(const ProgramPtr& prog, const std::string& filename);

  namespace Optimizer {
    void optimize(ProgramPtr& prog,
		  const std::string& filename,
		  bool opt,
		  bool emit_cfg);
  } //namespace Optimizer
  
} //namespace Lunaria::LIR

//---------------------------
//Register Allocation
namespace Lunaria::RegAlloc {
  void preprocess_x86_64(std::unique_ptr<LIR::Program>& prog);
  void allocateRegister_x86_64(std::unique_ptr<LIR::Program>& prog);
}

//---------------------------
//Code Generation
namespace Lunaria::CodeGen {
  void gen_x86_64(const std::unique_ptr<LIR::Program>&, bool opt);
}


#endif
