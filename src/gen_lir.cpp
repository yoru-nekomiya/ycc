//#include "slcc.hpp"
#include "lunaria.hpp"
#include "util.hpp"

namespace Lunaria::LIR {
  static int nreg = 1; //represents a virtual register number
  static std::shared_ptr<Function> func = nullptr;
  static BasicBlockPtr outBB = nullptr;
  static int label = 0;
  std::unordered_set<std::shared_ptr<Var>, VarSharedPtrHash, VarSharedPtrEqual> localVars;

static LirNodePtr
new_lir(LirKind opcode){
  auto lirNode = std::make_shared<LirNode>();
  lirNode->opcode = opcode;
  outBB->insts.push_back(lirNode);
  return std::move(lirNode);
}

static LirNodePtr
emit_lir(LirKind opcode,
	 const LirNodePtr& d,
	 const LirNodePtr& a,
	 const LirNodePtr& b){
  auto lirNode = new_lir(opcode);
  lirNode->d = d;
  lirNode->a = a;
  lirNode->b = b;
  return std::move(lirNode);
}

  static std::unordered_map<std::string, int> map_varName2nreg;
  LirNodePtr new_reg(const std::string& varName, int type_size){
    auto lirNode = std::make_shared<LirNode>();
    lirNode->opcode = LirKind::LIR_REG;  
    lirNode->vn = nreg++;
    lirNode->type_size = type_size;
    return std::move(lirNode);
  }

  LirNodePtr new_fixed_reg(int fixed_reg_num, int type_size){
    auto lirNode = std::make_shared<LirNode>();
    lirNode->opcode = LirKind::LIR_REG;
    lirNode->type_size = type_size;
    lirNode->is_fixed_reg = true;
    lirNode->frn = fixed_reg_num;
    return std::move(lirNode);
  }

static LirNodePtr
new_imm(long long imm){
  const int type_size = Lunaria::is_int32(imm) ? 4 : 8;
  auto d = new_reg("", type_size);
  auto lirNode = new_lir(LirKind::LIR_IMM);
  lirNode->vn = d->vn;
  lirNode->d = std::move(d);
  lirNode->imm = imm;
  return lirNode->d;
}

static BasicBlockPtr
new_bb(){
  auto bb = std::make_shared<BasicBlock>();
  //bb->label = label++;
  func->bbs.push_back(bb);
  return bb;
}

static LirNodePtr
load(const LirNodePtr& dst,
     const LirNodePtr& src,
     int type_size){
  auto node = emit_lir(LirKind::LIR_LOAD, dst, nullptr, src);
  node->type_size = type_size;
  return node->d;
}

static LirNodePtr
br(const LirNodePtr& b,
   const BasicBlockPtr& then,
   const BasicBlockPtr& els){
  auto lirNode = new_lir(LirKind::LIR_BR);
  lirNode->b = b;
  lirNode->bb1 = then;
  lirNode->bb2 = els;
  return lirNode;
}

static LirNodePtr
jmp(const BasicBlockPtr& bb){
  auto lirNode = new_lir(LirKind::LIR_JMP);
  lirNode->bb1 = bb;
  return lirNode;
}

  static LirNodePtr
  jmp_arg(const BasicBlockPtr& bb,
	  const LirNodePtr& reg){
    auto lirNode = new_lir(LirKind::LIR_JMP);
    lirNode->bb1 = bb;
    lirNode->bbarg = reg;
    return lirNode;
  }

  LirNodePtr gen_expr_lir(const std::shared_ptr<HIR::HirNode>& hirNode);

static LirNodePtr gen_lval_lir(const std::shared_ptr<HIR::HirNode>& hirNode){
  if(hirNode->kind == HIR::HirKind::HIR_DEREF){
    return gen_expr_lir(hirNode->lhs);
  }
  if(hirNode->kind == HIR::HirKind::HIR_SUBSCRIPTED){
    //lhs in assign
    auto hirPtrAdd = HIR::new_binary(HIR::HirKind::HIR_PTR_ADD,
				       hirNode->lhs, hirNode->rhs);
    //hirPtrAdd->type = hirPtrAdd->lhs->type;
    HIR::add_type(hirPtrAdd);
    return gen_expr_lir(hirPtrAdd);
  }
  if(hirNode->kind == HIR::HirKind::HIR_MEMBER){
    auto r1 = new_reg("", hirNode->type->size);
    auto r2 = gen_lval_lir(hirNode->lhs);
    auto r3 = new_imm(hirNode->member->offset);
    emit_lir(LirKind::LIR_ADD, r1, r2, r3);
    return r1;
  }

  assert(hirNode->kind == HIR::HirKind::HIR_VAR);
  LirNodePtr lirNode = nullptr;
  if(hirNode->var->isLocal){
    lirNode = new_lir(LirKind::LIR_LVAR);
    auto d = new_reg(hirNode->var->name, /*hirNode->type->size*/hirNode->var->type->base ? hirNode->var->type->base->size : hirNode->var->type->size);
    lirNode->vn = d->vn;
    lirNode->d = std::move(d);
    lirNode->lvar = hirNode->var;
  } else {
    lirNode = new_lir(LirKind::LIR_LABEL_ADDR);
    auto d = new_reg(hirNode->var->name, /*hirNode->type->size*/hirNode->var->type->base ? hirNode->var->type->base->size : hirNode->var->type->size);
    lirNode->vn = d->vn;
    lirNode->d = std::move(d);
    lirNode->name = hirNode->var->name;
  }
  return lirNode->d;
}

static LirNodePtr
gen_binop_lir(LirKind opcode,
	      const std::shared_ptr<HIR::HirNode>& hirNode){
  auto d = new_reg("", hirNode->type->base ? hirNode->type->base->size : hirNode->type->size);
  auto a = gen_expr_lir(hirNode->lhs);
  auto b = gen_expr_lir(hirNode->rhs);  
  auto lirNode = emit_lir(opcode, d, a, b);
  lirNode->type_base_size = (hirNode->type->base) ? hirNode->type->base->size : 0;
  return lirNode->d;
}

  static int id_local_var = 0;
  static std::shared_ptr<Lunaria::Var> new_lvar(const std::string& name, const std::shared_ptr<Lunaria::Type>& type){
    auto var = std::make_shared<Lunaria::Var>(name, type, true);
    var->id = id_local_var++;
    auto p = localVars.insert(var);
    assert(p.second && "local var is not inserted to localVars");
    return var;
  }

  static LirNodePtr
  gen_op_assign(HIR::HirKind k,
		const std::shared_ptr<HIR::HirNode>& hirNode){
    //a op= b --> T* t = &a; *t = *t op b;
    //T* t = &a;
    static int i = 0;
    auto hirAssign_t = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    auto t = new_lvar("__tmp_var_opassign__" + std::to_string(i++), pointer_to(hirNode->lhs->type));
    hirAssign_t->lhs = HIR::new_var_node(t);
    auto rhs_t = HIR::new_node(HIR::HirKind::HIR_ADDR);
    rhs_t->lhs = hirNode->lhs;
    hirAssign_t->rhs = rhs_t;
    HIR::add_type(hirAssign_t);
    gen_expr_lir(hirAssign_t);
    
    //*t = *t op b;
    auto hirAssign_op = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    auto lhs_op = HIR::new_node(HIR::HirKind::HIR_DEREF);
    lhs_op->lhs = HIR::new_var_node(t);
    hirAssign_op->lhs = lhs_op;
    
    auto op_node = HIR::new_node(k);
    auto lhs_op_node = HIR::new_node(HIR::HirKind::HIR_DEREF);
    lhs_op_node->lhs = HIR::new_var_node(t);
    op_node->lhs = lhs_op_node;
    op_node->rhs = hirNode->rhs;
    hirAssign_op->rhs = op_node;
    HIR::add_type(hirAssign_op);
    auto rlt = gen_expr_lir(hirAssign_op);
    return rlt;
  }
  
LirNodePtr
gen_expr_lir(const std::shared_ptr<HIR::HirNode>& hirNode){
  switch(hirNode->kind){
  case HIR::HirKind::HIR_IMM:
    return new_imm(hirNode->val);
  case HIR::HirKind::HIR_NULL:
    return nullptr;
  case HIR::HirKind::HIR_ADD:
    return gen_binop_lir(LirKind::LIR_ADD, hirNode);
  case HIR::HirKind::HIR_SUB:
    return gen_binop_lir(LirKind::LIR_SUB, hirNode);
  case HIR::HirKind::HIR_MUL:
    return gen_binop_lir(LirKind::LIR_MUL, hirNode);
  case HIR::HirKind::HIR_DIV:
    return gen_binop_lir(LirKind::LIR_DIV, hirNode);
  case HIR::HirKind::HIR_REM:
    return gen_binop_lir(LirKind::LIR_REM, hirNode);
  case HIR::HirKind::HIR_LT:
    return gen_binop_lir(LirKind::LIR_LT, hirNode);
  case HIR::HirKind::HIR_LE:
    return gen_binop_lir(LirKind::LIR_LE, hirNode);
  case HIR::HirKind::HIR_EQ:
    return gen_binop_lir(LirKind::LIR_EQ, hirNode);
  case HIR::HirKind::HIR_NE:
    return gen_binop_lir(LirKind::LIR_NE, hirNode);
  case HIR::HirKind::HIR_PTR_ADD:
    return gen_binop_lir(LirKind::LIR_PTR_ADD, hirNode);
  case HIR::HirKind::HIR_PTR_SUB:
    return gen_binop_lir(LirKind::LIR_PTR_SUB, hirNode);
  case HIR::HirKind::HIR_PTR_DIFF:
    return gen_binop_lir(LirKind::LIR_PTR_DIFF, hirNode);
  case HIR::HirKind::HIR_SHL:
    return gen_binop_lir(LirKind::LIR_SHL, hirNode);
  case HIR::HirKind::HIR_SAR:
    return gen_binop_lir(LirKind::LIR_SAR, hirNode);
  case HIR::HirKind::HIR_BITOR:
    return gen_binop_lir(LirKind::LIR_BITOR, hirNode);
  case HIR::HirKind::HIR_BITXOR:
    return gen_binop_lir(LirKind::LIR_BITXOR, hirNode);
  case HIR::HirKind::HIR_BITAND:
    return gen_binop_lir(LirKind::LIR_BITAND, hirNode);
  case HIR::HirKind::HIR_PRE_INC: {
    //++i -> i=i+1
    auto hirAssign = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    hirAssign->lhs = hirNode->lhs;
    auto num_node = HIR::new_num(1);
    hirAssign->rhs = HIR::new_add(hirNode->lhs,
				    num_node);
    HIR::add_type(hirAssign);
    return gen_expr_lir(hirAssign);
  }
  case HIR::HirKind::HIR_PRE_DEC: {
    //--i -> i=i-1
    auto hirAssign = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    hirAssign->lhs = hirNode->lhs;
    auto num_node = HIR::new_num(1);
    hirAssign->rhs = HIR::new_sub(hirNode->lhs,
				    num_node);
    HIR::add_type(hirAssign);
    return gen_expr_lir(hirAssign);
  }
  case HIR::HirKind::HIR_POST_INC: {
    //i++ -> t=i; i=i+1; t;
    //t=i
    static int i = 0;
    auto hirAssign_t = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    auto t = new_lvar("__tmp_var_postinc__" + std::to_string(i++), hirNode->lhs->type);
    hirAssign_t->lhs = HIR::new_var_node(t);
    hirAssign_t->rhs = hirNode->lhs;
    HIR::add_type(hirAssign_t);
    auto rlt = gen_expr_lir(hirAssign_t);

    //i=i+1
    auto hirAssign_i = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    hirAssign_i->lhs = hirNode->lhs;
    auto num_node = HIR::new_num(1);
    hirAssign_i->rhs = HIR::new_add(hirNode->lhs, num_node);
    HIR::add_type(hirAssign_i);
    gen_expr_lir(hirAssign_i);

    //t;
    return rlt;
  }
  case HIR::HirKind::HIR_POST_DEC: {
    //i-- -> t=i; i=i-1; t;
    //t=i
    static int i = 0;
    auto hirAssign_t = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    auto t = new_lvar("__tmp_var_postdec__" + std::to_string(i++), hirNode->lhs->type);
    hirAssign_t->lhs = HIR::new_var_node(t);
    hirAssign_t->rhs = hirNode->lhs;
    HIR::add_type(hirAssign_t);
    auto rlt = gen_expr_lir(hirAssign_t);

    //i=i-1
    auto hirAssign_i = HIR::new_node(HIR::HirKind::HIR_ASSIGN);
    hirAssign_i->lhs = hirNode->lhs;
    auto num_node = HIR::new_num(1);
    hirAssign_i->rhs = HIR::new_sub(hirNode->lhs, num_node);
    HIR::add_type(hirAssign_i);
    gen_expr_lir(hirAssign_i);

    //t;
    return rlt;
  }
  case HIR::HirKind::HIR_VAR: {
    if(hirNode->type->kind == Lunaria::TypeKind::ARRAY){
      return gen_lval_lir(hirNode);
    }    
    auto reg = new_reg(hirNode->var->name, hirNode->var->type->base ? hirNode->var->type->base->size : hirNode->var->type->size);
    auto node_lval = gen_lval_lir(hirNode);
    auto lirNode = load(reg, node_lval, hirNode->type->size);
    return lirNode;
  }
  case HIR::HirKind::HIR_MEMBER: {
    auto reg = new_reg("", hirNode->type->size);
    auto node_lval = gen_lval_lir(hirNode);
    auto lirNode = load(reg, node_lval, hirNode->type->size);
    return lirNode;
  }
  case HIR::HirKind::HIR_CAST: {
    auto b = gen_expr_lir(hirNode->lhs);
    auto lirNode = new_lir(LirKind::LIR_CAST);
    lirNode->d = new_reg("", hirNode->type->size);
    lirNode->b = b;
    lirNode->type_size = hirNode->type->size;
    return lirNode->d;
  }
  case HIR::HirKind::HIR_ASSIGN: {
    auto a = gen_lval_lir(hirNode->lhs);
    auto b = gen_expr_lir(hirNode->rhs);
    auto lirNode = emit_lir(LirKind::LIR_STORE, nullptr, a, b);
    lirNode->type_size = hirNode->type->size;
    auto reg = new_reg("", hirNode->type->base ? hirNode->type->base->size : hirNode->type->size);
    return load(reg, a, hirNode->type->size);
  }
  case HIR::HirKind::HIR_ADD_ASSIGN: {
    const HIR::HirKind kind = hirNode->lhs->type->base ? HIR::HirKind::HIR_PTR_ADD : HIR::HirKind::HIR_ADD;
    return gen_op_assign(kind, hirNode);
  }
  case HIR::HirKind::HIR_SUB_ASSIGN: {
    const HIR::HirKind kind = hirNode->lhs->type->base ? HIR::HirKind::HIR_PTR_SUB : HIR::HirKind::HIR_SUB;
    return gen_op_assign(kind, hirNode);
  }
  case HIR::HirKind::HIR_MUL_ASSIGN: {
    return gen_op_assign(HIR::HirKind::HIR_MUL, hirNode);
  }
  case HIR::HirKind::HIR_DIV_ASSIGN: {
    return gen_op_assign(HIR::HirKind::HIR_DIV, hirNode);
  }
  case HIR::HirKind::HIR_RETURN: {
    LirNodePtr a = nullptr;
    LirNodePtr mov = nullptr;
    if(hirNode->lhs){
      a = gen_expr_lir(hirNode->lhs);
      mov = new_lir(LirKind::LIR_MOV);
      mov->d = new_fixed_reg(0, 8);
      mov->b = a;
    }
    
    auto lirNode = new_lir(LirKind::LIR_RETURN);
    lirNode->a = mov ? mov->d : nullptr;
    outBB = new_bb();
    return lirNode->a;
  }
  case HIR::HirKind::HIR_IF: {
    /*
    auto then = new_bb();
    auto els = new_bb();
    auto last = new_bb();
    */
    auto node_cond = gen_expr_lir(hirNode->cond);
    auto then = new_bb();
    auto els = new_bb();
    br(node_cond, then, els);

    outBB = then;
    gen_expr_lir(hirNode->then);
    auto last = new_bb();
    jmp(last);

    outBB = els;
    if(hirNode->els){
      gen_expr_lir(hirNode->els);
    }
    jmp(last);

    outBB = last;
    return nullptr;
  }
  case HIR::HirKind::HIR_WHILE: {
    auto cond = new_bb();
    auto body = new_bb();
    hirNode->_break = new_bb();
    hirNode->_continue = cond;

    jmp(cond);
    outBB = cond;
    auto node_cond = gen_expr_lir(hirNode->cond);
    br(node_cond, body, hirNode->_break);

    outBB = body;
    gen_expr_lir(hirNode->then);
    jmp(cond);

    outBB = hirNode->_break;
    auto exit = new_bb();
    jmp(exit);
    outBB = exit;
    return nullptr;
  }
  case HIR::HirKind::HIR_DO_WHILE: {
    BasicBlockPtr body = new_bb();
    hirNode->_continue = new_bb();
    hirNode->_break = new_bb();

    jmp(body);

    outBB = body;
    gen_expr_lir(hirNode->then);
    jmp(hirNode->_continue);

    outBB = hirNode->_continue;
    auto r = gen_expr_lir(hirNode->cond);
    br(r, body, hirNode->_break);

    outBB = hirNode->_break;
    auto exit = new_bb();
    jmp(exit);
    outBB = exit;
    return nullptr;
  }
  case HIR::HirKind::HIR_FOR: {
    auto cond = new_bb();
    auto body = new_bb();
    hirNode->_continue = new_bb();
    hirNode->_break = new_bb();
    
    if(hirNode->init){
      gen_expr_lir(hirNode->init);
    }
    jmp(cond);

    outBB = cond;
    if(hirNode->cond){
      auto node_cond = gen_expr_lir(hirNode->cond);
      br(node_cond, body, hirNode->_break);
    } else {
      jmp(body);
    }

    outBB = body;
    gen_expr_lir(hirNode->then);
    jmp(hirNode->_continue);

    outBB = hirNode->_continue;
    if(hirNode->inc){
      gen_expr_lir(hirNode->inc);
    }
    jmp(cond);

    outBB = hirNode->_break;
    auto exit = new_bb();
    jmp(exit);
    outBB = exit;
    return nullptr;
  }
  case HIR::HirKind::HIR_BREAK: {
    assert(hirNode->target_ast_id != -1);
    assert(HIR::map_astID2hirNode.contains(hirNode->target_ast_id));
    const auto target = HIR::map_astID2hirNode[hirNode->target_ast_id];
    assert(/*hirNode->*/target != nullptr);
    assert(/*hirNode->*/target->_break != nullptr);
    jmp(/*hirNode->*/target->_break);
    outBB = new_bb();
    return nullptr;
  }
  case HIR::HirKind::HIR_CONTINUE: {
    assert(hirNode->target_ast_id != -1);
    assert(HIR::map_astID2hirNode.contains(hirNode->target_ast_id));
    const auto target = HIR::map_astID2hirNode[hirNode->target_ast_id];
    assert(/*hirNode->*/target != nullptr);
    assert(/*hirNode->*/target->_break != nullptr);
    jmp(/*hirNode->*/target->_continue);
    outBB = new_bb();
    return nullptr;
  }
  case HIR::HirKind::HIR_SWITCH: {
    hirNode->_break = new_bb();
    hirNode->_continue = new_bb();

    auto cond = gen_expr_lir(hirNode->cond);
    for(auto& _case: hirNode->cases){
      _case->_case_bb = new_bb();
      auto next = new_bb();
      auto reg = new_reg("", 4);
      const auto imm = new_imm(_case->val);
      emit_lir(LirKind::LIR_EQ, reg, cond, imm);
      br(reg, _case->_case_bb, next);
      outBB = next;
    }

    if(hirNode->_default){
      auto bb_default = new_bb();
      hirNode->_default->_case_bb = bb_default;
      jmp(bb_default);
    } else {
      jmp(hirNode->_break);
    }

    outBB = new_bb();

    for(const auto& n: hirNode->body){
      gen_expr_lir(n);
    }
    jmp(hirNode->_break);

    outBB = hirNode->_break;
    return nullptr;
  }
  case HIR::HirKind::HIR_CASE:
  case HIR::HirKind::HIR_DEFAULT: {
    assert(hirNode->_case_bb != nullptr);
    jmp(hirNode->_case_bb);
    outBB = hirNode->_case_bb;
    for(const auto& n: hirNode->body){
      gen_expr_lir(n);
    }
    return nullptr;
  }
  case HIR::HirKind::HIR_BLOCK: {
    LirNodePtr r = nullptr;
    for(const auto& n: hirNode->body){
      r = gen_expr_lir(n);
    }
    return r/*nullptr*/;
  }
  case HIR::HirKind::HIR_FUNCALL: {
    std::vector<LirNodePtr> args;
    int i = 1;
    for(const auto& n: hirNode->args){
      auto d = gen_expr_lir(n);
      args.push_back(d);

      auto mov = new_lir(LirKind::LIR_MOV);
      mov->d = new_fixed_reg(i++, 8);
      mov->b = d;
    }
    auto lirNode = new_lir(LirKind::LIR_FUNCALL);
    lirNode->d = new_fixed_reg(0, hirNode->type->size);
    lirNode->funcName = hirNode->funcName;
    lirNode->args = std::move(args);

    auto mov = new_lir(LirKind::LIR_MOV);
    mov->d = new_reg("", hirNode->type->size);
    mov->b = lirNode->d;
    return mov->d;
  }
  case HIR::HirKind::HIR_DEREF: {
    if(hirNode->type->kind == Lunaria::TypeKind::ARRAY){
      return gen_expr_lir(hirNode->lhs);
    }
    auto reg = new_reg("", hirNode->type->size);
    auto lirNode = load(reg, gen_expr_lir(hirNode->lhs), hirNode->type->size);
    return lirNode;
  }
  case HIR::HirKind::HIR_ADDR: {
    return gen_lval_lir(hirNode->lhs);
  }
  case HIR::HirKind::HIR_SUBSCRIPTED: {
    //rhs in assign
    //a[i] -> *(a+i)
    auto hirPtrAdd = HIR::new_binary(HIR::HirKind::HIR_PTR_ADD,
			       hirNode->lhs, hirNode->rhs);
    //hirPtrAdd->type = hirPtrAdd->lhs->type;
    HIR::add_type(hirPtrAdd);
    auto hirDeref = HIR::new_node(HIR::HirKind::HIR_DEREF);
    hirDeref->lhs = hirPtrAdd;
    //hirDeref->type = hirDeref->lhs->type->base;
    HIR::add_type(hirDeref);
    return gen_expr_lir(hirDeref);
  }
  case HIR::HirKind::HIR_LOGOR: {
    const auto r1 = gen_expr_lir(hirNode->lhs);
    BasicBlockPtr bb = new_bb();
    BasicBlockPtr set1 = new_bb();
    br(r1, set1, bb);

    outBB = bb;
    const auto r2 = gen_expr_lir(hirNode->rhs);
    BasicBlockPtr set0 = new_bb();
    br(r2, set1, set0);

    outBB = set0;
    const auto zero = new_imm(0);
    BasicBlockPtr last = new_bb();
    jmp_arg(last, zero);

    outBB = set1;
    const auto one = new_imm(1);
    jmp_arg(last, one);

    outBB = last;
    outBB->param = new_reg("", 4);
    return outBB->param;
  }
  case HIR::HirKind::HIR_LOGAND: {
    const auto r1 = gen_expr_lir(hirNode->lhs);
    BasicBlockPtr bb = new_bb();
    BasicBlockPtr set0 = new_bb();
    br(r1, bb, set0);

    outBB = bb;
    const auto r2 = gen_expr_lir(hirNode->rhs);
    BasicBlockPtr set1 = new_bb();
    br(r2, set1, set0);

    outBB = set0;
    const auto zero = new_imm(0);
    BasicBlockPtr last = new_bb();
    jmp_arg(last, zero);

    outBB = set1;
    const auto one = new_imm(1);
    jmp_arg(last, one);

    outBB = last;
    outBB->param = new_reg("", 4);
    return outBB->param;
  }
  case HIR::HirKind::HIR_NOT: {
    auto d = new_reg("", hirNode->type->size);
    auto a = gen_expr_lir(hirNode->lhs);
    auto zero = new_imm(0);
    emit_lir(LirKind::LIR_EQ, d, a, zero);
    return d;
  }
  case HIR::HirKind::HIR_BITNOT: {
    auto d = new_reg("", hirNode->type->size);
    auto a = gen_expr_lir(hirNode->lhs);
    auto num = new_imm(-1);
    emit_lir(LirKind::LIR_BITXOR, d, a, num);
    return d;
  }
  case HIR::HirKind::HIR_CONDITIONAL: {
    auto then = new_bb();
    auto els = new_bb();

    const auto cond = gen_expr_lir(hirNode->cond);
    br(cond, then, els);

    outBB = then;
    const auto lir_then = gen_expr_lir(hirNode->then);
    auto last = new_bb();
    jmp_arg(last, lir_then);

    outBB = els;
    const auto lir_els = gen_expr_lir(hirNode->els);
    jmp_arg(last, lir_els);

    outBB = last;
    outBB->param = new_reg("", 8);
    return outBB->param;
  }
  } //switch
  return nullptr;
}

  static void gen_param(std::shared_ptr<Lunaria::Var> param,
			unsigned int i){
    auto lirNode = new_lir(LirKind::LIR_STORE_ARG);
    lirNode->lvar = param;
    lirNode->imm = i;
    lirNode->type_size = param->type->size;
    return;
  }

std::unique_ptr<Program>
generateLirNode(const std::unique_ptr<HIR::Program>& prog){
  auto progLir = std::make_unique<Program>();
  progLir->globalVars = prog->globalVars;
  
  for(auto& fn: prog->fns){
    auto fnLir = std::make_shared<Function>();
    fnLir->name = fn->name;
    fnLir->params = fn->params;
    localVars = fn->localVars;
    id_local_var = localVars.size();
    
    func = fnLir;
    outBB = new_bb();

    unsigned int i = 0;
    for(const auto& param: fn->params){
      gen_param(param, i++);
    }
    
    for(const auto& hirNode: fn->body){
      gen_expr_lir(hirNode);
    }
    fnLir->localVars = localVars;

    //calculate local variable offset size
    int offset = 0;
    for(const auto& lvar: fnLir->localVars){
      offset = Lunaria::align_to(offset, lvar->type->align);
      offset += lvar->type->size;
      lvar->offset = offset;
    }
    
    progLir->fns.push_back(fnLir);    
  }
  return progLir;
}

  static void print_lir_formatted(std::ofstream& f, const ConstLirNodePtr& i);
  void dumpLIR(const std::unique_ptr<Program>& prog, const std::string& filename){
    std::ofstream f;
    f.open(filename);
    if(!f.is_open()){
      std::cerr << "cannot open lir file\n";
      exit(1);
    }    

    for(const auto& fn: prog->fns){
      f << "FUNCTION " << fn->name << ":\n";
      for(const auto& bb: fn->bbs){
	f << "BB_" << bb->label << ":\n";	
	for(const auto& i: bb->insts){
	  print_lir_formatted(f, i);
	} //for i
	f << '\n';
      } //for bb
    } //for fn
    
    f.close();
  }

  std::string print_lir(const ConstLirNodePtr& i, bool is_cfg_mode){
    //std::cerr << "-----print_lir():" << std::endl;
    const int d = i->d ? i->d->vn : 0;
    const int a = i->a ? i->a->vn : 0;
    const int b = i->b ? i->b->vn : 0;

    std::string ret;
    switch(i->opcode){
    case LirKind::LIR_MOV:
      if(is_imm(i->b)){
	ret = std::format("v{} <- {}", d, i->b->imm);
      } else {
	if(i->b->is_fixed_reg){
	  ret = std::format("v{} <- fix_reg_{}", d, i->b->frn);
	} else if(i->d->is_fixed_reg){
	  ret = std::format("fix_reg_{} <- v{}", i->d->frn, b);
	}
	else {
	  ret = std::format("v{} <- v{}", d, b);
	}
      }
      break;
    case LirKind::LIR_IMM:
      ret = std::format("v{} <- {}", d, i->imm);
      break;
    case LirKind::LIR_ADD:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} + {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} + v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} + {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} + v{}", d, a, b);
      }
      break;
    case LirKind::LIR_SUB:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} - {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} - v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} - {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} - v{}", d, a, b);
      }
      break;
    case LirKind::LIR_MUL:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} * {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} * v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} * {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} * v{}", d, a, b);
      }
      break;
    case LirKind::LIR_MULHIGH:
      ret = std::format("v{} <- v{} * v{} (HIGH)", d, a, b);
      break;
    case LirKind::LIR_MAD:
      ret = std::format("v{} <- v{} + v{} * {}", d, a, b, i->scale);
      break;
    case LirKind::LIR_DIV:
      ret = std::format("v{} <- v{} / v{}", d, a, b);
      break;
    case LirKind::LIR_REM:
      ret = std::format("v{} <- v{} % v{}", d, a, b);
      break;
    case LirKind::LIR_LT:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} < {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} < v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} < {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} < v{}", d, a, b);
      }
      break;
    case LirKind::LIR_LE:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} <= {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} <= v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} <= {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} <= v{}", d, a, b);
      }
      break;
    case LirKind::LIR_EQ:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} == {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} == v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} == {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} == v{}", d, a, b);
      }
      break;
    case LirKind::LIR_NE:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} != {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} != v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} != {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} != v{}", d, a, b);
      }
      break;
    case LirKind::LIR_LVAR:
      ret = std::format("Load_lvar: v{} <- [rbp-{}]", d, i->lvar->offset);
      break;
    case LirKind::LIR_LOAD:
      ret = std::format("Load: v{} <- [v{}]", d, b);
      break;
    case LirKind::LIR_LOAD_SPILL:{
      const int os = i->lvar ? i->lvar->offset : i->offset;
      ret = std::format("Load_spill: v{} <- [rbp-{}]", d, os);
      break;
    }
    case LirKind::LIR_LOAD_STACK:
      ret = std::format("Load_stack: v{} <- [rbp-{}]", d, i->lvar->offset);
      break;
    case LirKind::LIR_LOAD_LABEL:
      ret = std::format("Load_label: v{} <- [{}]", d, i->name);
      break;
    case LirKind::LIR_STORE:
      if(is_imm(i->b)){
	ret = std::format("Store: [v{}] <- {}", a, i->b->imm);
      } else {
	ret = std::format("Store: [v{}] <- v{}", a, b);
      }
      break;
    case LirKind::LIR_STORE_SPILL:{
      const int os = i->lvar ? i->lvar->offset : i->offset;
      ret = std::format("Store_spill: [rbp-{}] <- v{}", os, a);
      break;
    }
    case LirKind::LIR_STORE_ARG:
      ret = std::format("Store_arg: [rbp-{}] <- argreg({})", i->lvar->offset, i->imm);
      break;
    case LirKind::LIR_STORE_STACK:
      if(is_imm(i->b)){
	ret = std::format("Store_stack: [rbp-{}] <- {}", i->lvar->offset, i->b->imm);
      } else {
	ret = std::format("Store_stack: [rbp-{}] <- v{}", i->lvar->offset, b);
      }
      break;
    case LirKind::LIR_STORE_LABEL:
      if(is_imm(i->b)){
	ret = std::format("Store_label: [{}] <- {}", i->name, i->b->imm);
      } else {
	ret = std::format("Store_label: [{}] <- v{}", i->name, b);
      }
      break;
    case LirKind::LIR_RETURN:
      if(i->a != nullptr){
	if(is_imm(i->a)){
	  ret = std::format("Return {}", i->a->imm);
	} else {
	  ret = std::format("Return v{}", a);
	}
      } else {
	ret = "Return";
      }
      break;
    case LirKind::LIR_BR:
      if(is_imm(i->b)){
	ret = std::format("br {}, BB_{}, BB_{}", i->b->imm, i->bb1->label, i->bb2->label);
      } else {
	ret = std::format("br v{}, BB_{}, BB_{}", b, i->bb1->label, i->bb2->label);
      }
      break;
    case LirKind::LIR_JMP: {
      std::string s;
      if(i->bbarg){
	if(is_imm(i->bbarg)){
	  if(is_cfg_mode){
	    s = std::format("BBARG: v{} <- {}\\l", i->bb1->param->vn, i->bbarg->imm);
	  } else {
	    s = std::format("BBARG: v{} <- {}\n", i->bb1->param->vn, i->bbarg->imm);
	  }
	} else {
	  if(is_cfg_mode){
	    s = std::format("BBARG: v{} <- v{}\\l", i->bb1->param->vn, i->bbarg->vn);
	  } else {
	    s = std::format("BBARG: v{} <- v{}\n", i->bb1->param->vn, i->bbarg->vn);
	  }
	}
      }
      ret = s + std::format("  jmp BB_{}", i->bb1->label);
      break;
    }
    case LirKind::LIR_FUNCALL: {
      std::string s = std::format("fix_reg_{} <- call {}(", /*d*/i->d->frn, i->funcName);
      if(i->args.size() != 0){
	if(is_imm(i->args[0])){
	  s += std::format("{}", i->args[0]->imm);
	} else {
	  s += std::format("v{}", i->args[0]->vn);
	}
      }
      for(int j = 1; j < i->args.size(); j++){
	if(is_imm(i->args[j])){
	  s += std::format(", {}", i->args[j]->imm);
	} else {
	  s += std::format(", v{}", i->args[j]->vn);
	}
      }
      ret = (s += ")");
      break;
    }
    case LirKind::LIR_PTR_ADD:
      if(is_imm(i->a)){
	ret = std::format("PTR_ADD: v{} <- {} + v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("PTR_ADD: v{} <- v{} + {}", d, a, i->b->imm);
      } else {
	ret = std::format("PTR_ADD: v{} <- v{} + v{}", d, a, b);
      }
      break;
    case LirKind::LIR_PTR_SUB:
      if(is_imm(i->a)){
	ret = std::format("PTR_SUB: v{} <- {} - v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("PTR_SUB: v{} <- v{} - {}", d, a, i->b->imm);
      } else {
	ret = std::format("PTR_SUB: v{} <- v{} - v{}", d, a, b);
      }
      break;
    case LirKind::LIR_PTR_DIFF:
      ret = std::format("PTR_DIFF: v{} <- v{} - v{}", d, a, b);
      break;
    case LirKind::LIR_LABEL_ADDR:
      ret = std::format("Load_global: v{} <- {}", d, i->name);
      break;
    case LirKind::LIR_SHL:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} << {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} << v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} << {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} << v{}", d, a, b);
      }
      break;
    case LirKind::LIR_SHR:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} >> {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} >> v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} >> {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} >> v{}", d, a, b);
      }
      break;
    case LirKind::LIR_SAR:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} >>(arith) {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} >>(arith) v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} >>(arith) {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} >>(arith) v{}", d, a, b);
      }
      break;
    case LirKind::LIR_BITOR:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} | {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} | v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} | {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} | v{}", d, a, b);
      }
      break;
    case LirKind::LIR_BITXOR:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} ^ {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} ^ v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} ^ {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} ^ v{}", d, a, b);
      }
      break;
    case LirKind::LIR_BITAND:
      if(is_imm(i->a) && is_imm(i->b)){	
	ret = std::format("v{} <- {} & {}", d, i->a->imm, i->b->imm);
      } else if(is_imm(i->a)){
	ret = std::format("v{} <- {} & v{}", d, i->a->imm, b);
      } else if(is_imm(i->b)){
	ret = std::format("v{} <- v{} & {}", d, a, i->b->imm);
      } else {
	ret = std::format("v{} <- v{} & v{}", d, a, b);
      }
      break;
    case LirKind::LIR_CAST:
      if(is_imm(i->b)){
	ret = std::format("Cast: v{} <- {} ({}byte)", d, i->b->imm, i->type_size);
      } else {
	ret = std::format("Cast: v{} <- v{} ({}byte)", d, b, i->type_size);
      }
      break;
    default:
      std::cerr << "find unknown LIR when printing LIR\n";
      exit(1);
    } //switch
    return ret;
  }

  static void print_lir_formatted(std::ofstream& f,
				  const ConstLirNodePtr& i){
    f << "  ";
    f << print_lir(i, false);
    f << "\n";
  }
} //namespace Lunaria::LIR
