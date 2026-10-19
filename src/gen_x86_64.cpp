//#include "slcc.hpp"
#include "lunaria.hpp"
#include "util.hpp"

namespace Lunaria::CodeGen {
  static std::array<std::string, 14> regs8;
  static std::array<std::string, 14> regs16;
  static std::array<std::string, 14> regs32;
  static std::array<std::string, 14> regs;

  /*
  static const std::string regs8[] = {"r10b", "r11b", "bl", "r12b", "r13b", "r14b", "r15b"};
  static const std::string regs16[] = {"r10w", "r11w", "bx", "r12w", "r13w", "r14w", "r15w"};
  static const std::string regs32[] = {"r10d", "r11d", "ebx", "r12d", "r13d", "r14d", "r15d"};
  static const std::string regs[] = {"r10", "r11", "rbx", "r12", "r13", "r14", "r15"};
  */
  /*
  static const std::string regs8[] = {"al", "dil", "sil", "dl", "cl", "r8b", "r9b",
				      "r10b", "r11b", "bl", "r12b", "r13b", "r14b", "r15b"};
  static const std::string regs16[] = {"ax", "di", "si", "dx", "cx", "r8w", "r9w",
				       "r10w", "r11w", "bx", "r12w", "r13w", "r14w", "r15w"};
  static const std::string regs32[] = {"eax", "edi", "esi", "edx", "ecx", "r8d", "r9d",
				       "r10d", "r11d", "ebx", "r12d", "r13d", "r14d", "r15d"};
  static const std::string regs[] = {"rax", "rdi", "rsi", "rdx", "rcx", "r8", "r9",
				     "r10", "r11", "rbx", "r12", "r13", "r14", "r15"};
  */
  static const std::string argregs8[] = {"dil", "sil", "dl", "cl", "r8b", "r9b"};
  static const std::string argregs16[] = {"di", "si", "dx", "cx", "r8w", "r9w"};
  static const std::string argregs32[] = {"edi", "esi", "edx", "ecx", "r8d", "r9d"}; 
  static const std::string argregs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};

  static const std::string fixed_regs[] = {"rax", "rdi", "rsi", "rdx", "rcx", "r8", "r9"};
  
  static std::string funcname = "";
  std::unordered_map<std::string, int> funcname_to_reg_pressure;

  static std::string reg(int r, int size){    
    if(size == 1) return regs8[r];    
    if(size == 2) return regs16[r];    
    if(size == 4) return regs32[r];
    assert(size == 8);
    return regs[r];       
  }

  static std::string argreg(int r, int size){
    if(size == 1) return argregs8[r];    
    if(size == 2) return argregs16[r];
    if(size == 4) return argregs32[r];    
    assert(size == 8);
    return argregs[r];
  }

  static std::string get_reg(int r, int size){
    if(size == 8) return regs[r];
    std::cerr << "size: " << size << std::endl;
    assert(size == 1 || size == 2 || size == 4);
    return regs32[r];
  }
  
static void print_cmp(const std::string& cmp,
		      const LIR::ConstLirNodePtr& lirNode){
  //print instructions for LT, LE, EQ, NE
  const int d = lirNode->d ? lirNode->d->rn : 0;
  const int a = lirNode->a ? lirNode->a->rn : 0;
  const int b = lirNode->b ? lirNode->b->rn : 0;

  if(is_imm(lirNode->b) && is_int32(lirNode->b)){
    std::cout << std::format("  cmp {}, {}\n", regs[a], lirNode->b->imm);
  } else {
    std::cout << std::format("  cmp {}, {}\n", regs[a], regs[b]); //the result is stored in the flag register
  }
  std::cout << std::format("  {} {}\n", cmp, regs8[d]); //store the result stored in the flag register into an 8-bit register
  
  std::cout << std::format("  movzb {}, {}\n", regs[d], regs8[d]); //clear the upper 56 bits of the 64-bit register to zero
}

  static std::string get_size_qualifier(int size){
    if(size == 1) return std::string("byte ptr");    
    if(size == 2) return std::string("word ptr");    
    if(size == 4) return std::string("dword ptr");
    assert(size == 8);
    return std::string("qword ptr");
  }

  static void load(const LIR::ConstLirNodePtr& lirNode){
    const int d = lirNode->d ? lirNode->d->rn : 0;
    const int b = lirNode->b ? lirNode->b->rn : 0;
    const int size = lirNode->type_size;
    //signed extension
    if(size == 1){
      std::cout << std::format("  movsx {}, byte ptr [{}]\n", regs[d], regs[b]);
    } else if(size == 2){
      std::cout << std::format("  movsx {}, word ptr [{}]\n", regs[d], regs[b]);
    } else if(size == 4){
      std::cout << std::format("  movsxd {}, dword ptr [{}]\n", regs[d], regs[b]);
    } else {
      assert(size == 8);
      std::cout << std::format("  mov {}, [{}]\n", regs[d], regs[b]);
    }
  }

  static void load_from_stack(const LIR::ConstLirNodePtr& lirNode){
    assert(lirNode->d != nullptr);
    const int d = lirNode->d ? lirNode->d->rn : 0;
    const int size = lirNode->type_size;
    const int os = lirNode->lvar->offset;
    //signed extension
    if(size == 1){
      std::cout << std::format("  movsx {}, byte ptr [rbp-{}]\n", regs[d], os);
    } else if(size == 2){
      std::cout << std::format("  movsx {}, word ptr [rbp-{}]\n", regs[d], os);
    } else if(size == 4){
      std::cout << std::format("  movsxd {}, dword ptr [rbp-{}]\n", regs[d], os);
    } else {
      assert(size == 8);
      std::cout << std::format("  mov {}, [rbp-{}]\n", regs[d], os);
    }
  }
  
  static void load_from_label(const LIR::ConstLirNodePtr& lirNode){
    const int d = lirNode->d ? lirNode->d->rn : 0;
    const int size = lirNode->type_size;
    const std::string label = lirNode->name;
    //signed extension
    if(size == 1){
      std::cout << std::format("  movsx {}, byte ptr [{}]\n", regs[d], label);
    } else if(size == 2){
      std::cout << std::format("  movsx {}, word ptr [{}]\n", regs[d], label);
    } else if(size == 4){
      std::cout << std::format("  movsxd {}, dword ptr [{}]\n", regs[d], label);
    } else {
      assert(size == 8);
      std::cout << std::format("  mov {}, [{}]\n", regs[d], label);
    }
  }

  static void load_for_spill(const LIR::ConstLirNodePtr& lirNode){
    const int d = lirNode->d ? lirNode->d->rn : 0;
    const int size = lirNode->d->type_size;
    const int os = lirNode->lvar ? lirNode->lvar->offset : lirNode->offset;
    //signed extension
    if(size == 1){
      std::cout << std::format("  movsx {}, byte ptr [rbp-{}]\n", regs[d], os);
    } else if(size == 2){
      std::cout << std::format("  movsx {}, word ptr [rbp-{}]\n", regs[d], os);
    } else if(size == 4){
      std::cout << std::format("  movsxd {}, dword ptr [rbp-{}]\n", regs[d], os);
    } else {
      assert(size == 8);
      std::cout << std::format("  mov {}, [rbp-{}]\n", regs[d], os);
    }
  }

  static void truncate(const LIR::ConstLirNodePtr& lirNode){
    const int size = lirNode->type_size;
    const int d = lirNode->d ? lirNode->d->rn : 0;
    const int b = lirNode->b ? lirNode->b->rn : 0;
    //signed trancate (type extension)
    if(size == 1){
      if(is_imm(lirNode->b)){
	int8_t truncated_val = (int8_t)lirNode->b->imm;
	std::cout << std::format("  mov {}, {}\n", regs[d], (int64_t)truncated_val);
	/*
	std::cout << std::format("  mov {}, {}\n", regs8[d], lirNode->b->imm);
	std::cout << std::format("  movsx {}, {}\n", regs[d], regs8[d]);
	*/
      } else {
	std::cout << std::format("  movsx {}, {}\n", regs[d], regs8[b]);
      }
    } else if(size == 2){
      if(is_imm(lirNode->b)){
	int16_t truncated_val = (int16_t)lirNode->b->imm;
	std::cout << std::format("  mov {}, {}\n", regs[d], (int64_t)truncated_val);
	/*
	std::cout << std::format("  mov {}, {}\n", regs16[d], lirNode->b->imm);
	std::cout << std::format("  movsx {}, {}\n", regs[d], regs16[d]);
	*/
      } else {
	std::cout << std::format("  movsx {}, {}\n", regs[d], regs16[b]);
      }
    } else if(size == 4){
      if(is_imm(lirNode->b)){
	int32_t truncated_val = (int32_t)lirNode->b->imm;
	std::cout << std::format("  mov {}, {}\n", regs[d], (int64_t)truncated_val);
	/*
	std::cout << std::format("  mov {}, {}\n", regs32[d], lirNode->b->imm);
	std::cout << std::format("  movsxd {}, {}\n", regs[d], regs32[d]);
	*/
      } else {
	std::cout << std::format("  movsxd {}, {}\n", regs[d], regs32[b]);
      }
    } else {
      assert(size == 8);
      if(is_imm(lirNode->b)){
	std::cout << std::format("  mov {}, {}\n", regs[d], lirNode->b->imm);
      } else {
	if(d != b)
	  std::cout << std::format("  mov {}, {}\n", regs[d], regs[b]);
      }
    }
  }

static void gen(const LIR::ConstLirNodePtr& lirNode){
  const int d = lirNode->d ? lirNode->d->rn : 0;
  const int a = lirNode->a ? lirNode->a->rn : 0;
  const int b = lirNode->b ? lirNode->b->rn : 0;

  //std::cerr << "gen_x64 inst: " << LIR::print_lir(lirNode, false) << std::endl;
  
  switch(lirNode->opcode){
  case LIR::LirKind::LIR_MOV:
    if(lirNode->d->is_fixed_reg){
      if(fixed_regs[lirNode->d->frn] != regs[b])
	std::cout << std::format("  mov {}, {}\n", fixed_regs[lirNode->d->frn], regs[b]);
    }
    else if(is_imm(lirNode->b)){
      if(is_int32(lirNode->b)){
	if(lirNode->b->imm == 0){
	  std::cout << std::format("  xor {}, {}\n", regs[d], regs[d]);
	} else {
	  std::cout << std::format("  mov {}, {}\n", regs[d], lirNode->b->imm);
	}
      } else {
	std::cout << std::format("  movabsq {}, {}\n", regs[d], lirNode->b->imm);
      }
    }
    else if(lirNode->b->is_fixed_reg){
      if(regs[d] != fixed_regs[lirNode->b->frn])
	std::cout << std::format("  mov {}, {}\n", regs[d], fixed_regs[lirNode->b->frn]);
    }
    else {
      if(d != b)
	std::cout << std::format("  mov {}, {}\n", regs[d], regs[b]);
    }
    break;
  case LIR::LirKind::LIR_IMM:
    if(is_int32(lirNode)){
      if(lirNode->imm == 0){
	std::cout << std::format("  xor {}, {}\n", regs[d], regs[d]);
      } else {
	std::cout << std::format("  mov {}, {}\n", regs[d]/*get_reg(d, lirNode->d->type_size)*/, lirNode->imm);
      }
    } else {
      std::cout << std::format("  movabsq {}, {}\n", regs[d], lirNode->imm);
    }
    break;
  case LIR::LirKind::LIR_ADD:
    //64-bits immediate value is assumed to be stored in a register by movabsq before this instruction.
    // The instructions that can take 32-bits immediate value as its input are also assumed that.
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){      
      std::cout << std::format("  add {}, {}\n", regs[d]/*get_reg(d, lirNode->d->type_size)*/, lirNode->b->imm);
    } else {
      std::cout << std::format("  add {}, {}\n", regs[d]/*get_reg(d, lirNode->d->type_size)*/, regs[b]/*get_reg(b, lirNode->b->type_size)*/);
    }
    break;
  case LIR::LirKind::LIR_SUB:
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      std::cout << std::format("  sub {}, {}\n", regs[d], lirNode->b->imm);
    } else {
      std::cout << std::format("  sub {}, {}\n", regs[d], regs[b]);
    }
    break;
  case LIR::LirKind::LIR_MUL:
    /*
    std::cout << "  mov rax, " << regs[b] << std::endl;
    std::cout << "  imul " << regs[d] << std::endl;
    std::cout << "  mov " << regs[d] << ", rax" << std::endl;
    */
    //for 64 bit
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){      
      std::cout << std::format("  imul {}, {}, {}\n", regs[d], regs[d], lirNode->b->imm);
    } else {
      //In this style, discard the upper 64 bits of the result
      std::cout << std::format("  imul {}, {}\n", regs[d], regs[b]);
    }
    //TODO: for 128 bit
    break;
  case LIR::LirKind::LIR_MULHIGH:
    std::cout << std::format("  mov rax, {}\n", regs[b]);
    std::cout << std::format("  imul {}\n", regs[d]);
    std::cout << std::format("  mov {}, rdx\n", regs[d]);
    break;
  case LIR::LirKind::LIR_MAD:
    std::cout << std::format("  lea {}, [{}+{}*{}]\n", regs[d], regs[d], regs[b], lirNode->scale);
    break;
  case LIR::LirKind::LIR_DIV:
    std::cout << "  mov rax, " << regs[d] << '\n';    
    std::cout << "  cqo\n";
    std::cout << "  idiv " << regs[b] << '\n';    
    std::cout << "  mov " << regs[d] << ", rax\n";
    break;
  case LIR::LirKind::LIR_REM:
    std::cout << "  mov rax, " << regs[d] << '\n';
    std::cout << "  cqo\n";
    std::cout << "  idiv " << regs[b] << '\n';
    std::cout << "  mov " << regs[d] << ", rdx\n";
    break;
  case LIR::LirKind::LIR_LT:
    print_cmp("setl", lirNode);
    break;
  case LIR::LirKind::LIR_LE:
    print_cmp("setle", lirNode);
    break;
  case LIR::LirKind::LIR_EQ:
    print_cmp("sete", lirNode);
    break;
  case LIR::LirKind::LIR_NE:
    print_cmp("setne", lirNode);
    break;
  case LIR::LirKind::LIR_SHL:
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      std::cout << std::format("  shl {}, {}\n", regs[d], lirNode->b->imm);
    } else {
      std::cout << std::format("  mov cl, {}\n", regs8[b]);
      std::cout << std::format("  shl {}, cl\n", regs[d]);
    }
    break;
  case LIR::LirKind::LIR_SHR:
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      std::cout << std::format("  shr {}, {}\n", regs[d], lirNode->b->imm);
    } else {
      std::cout << std::format("  mov cl, {}\n", regs8[b]);
      std::cout << std::format("  shr {}, cl\n", regs[d]);
    }
    
    break;
  case LIR::LirKind::LIR_SAR:
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      std::cout << std::format("  sar {}, {}\n", regs[d], lirNode->b->imm);
    } else {
      std::cout << std::format("  mov cl, {}\n", regs8[b]);
      std::cout << std::format("  sar {}, cl\n", regs[d]);
    }
    
    break;
  case LIR::LirKind::LIR_LVAR:
    std::cout << std::format("  lea {}, [rbp-{}]\n", regs[d], lirNode->lvar->offset);
    break;
  case LIR::LirKind::LIR_LABEL_ADDR:
    std::cout << std::format("  lea {}, {}\n", regs[d], lirNode->name);    
    break;
  case LIR::LirKind::LIR_LOAD:
    load(lirNode);
    break;
  case LIR::LirKind::LIR_LOAD_SPILL:
    std::cout << std::format("  mov {}, [rbp-{}]\n", regs[d], lirNode->lvar->offset);
    //load_for_spill(lirNode);
    break;
  case LIR::LirKind::LIR_LOAD_STACK:
    load_from_stack(lirNode);
    break;
  case LIR::LirKind::LIR_LOAD_LABEL:
    load_from_label(lirNode);
    break;
  case LIR::LirKind::LIR_STORE:
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      const auto q = get_size_qualifier(lirNode->type_size);
      std::cout << std::format("  mov {} [{}], {}\n", q, regs[a], lirNode->b->imm);
    } else {
      std::cout << std::format("  mov [{}], {}\n", regs[a], reg(b, lirNode->type_size));
    }
    break;
  case LIR::LirKind::LIR_STORE_SPILL:{
    std::cout << std::format("  mov [rbp-{}], {}\n", lirNode->lvar->offset, regs[a]);
    /*
    const int os = lirNode->lvar ? lirNode->lvar->offset : lirNode->offset;
    std::cout << std::format("  mov [rbp-{}], {}\n", os, reg(a, lirNode->a->type_size));
    */
    break;
  }
  case LIR::LirKind::LIR_STORE_ARG:    
    std::cout << std::format("  mov [rbp-{}], {}\n",
			     lirNode->lvar->offset,
			     argreg(lirNode->imm, lirNode->type_size));
    break;
  case LIR::LirKind::LIR_STORE_STACK:{
    const int os = lirNode->lvar->offset;
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){      
      const auto q = get_size_qualifier(lirNode->type_size);
      std::cout << std::format("  mov {} [rbp-{}], {}\n", q, os, lirNode->b->imm);
    } else {
      std::cout << std::format("  mov [rbp-{}], {}\n", os, reg(b, lirNode->type_size));
    }
    break;
  }
  case LIR::LirKind::LIR_STORE_LABEL:{
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){      
      const auto q = get_size_qualifier(lirNode->type_size);
      std::cout << std::format("  mov {} [{}], {}\n", q, lirNode->name, lirNode->b->imm);
    } else {
      std::cout << std::format("  mov [{}], {}\n", lirNode->name, reg(b, lirNode->type_size));
    }
    break;
  }
  case LIR::LirKind::LIR_RETURN:
    
    if(lirNode->a){
      if(is_imm(lirNode->a) && is_int32(lirNode->a)){
	std::cout << std::format("  mov rax, {}\n", lirNode->a->imm);
      } else if(!lirNode->a->is_fixed_reg
		&& regs[a] != "rax"){
	std::cout << std::format("  mov rax, {}\n", regs[a]);
      }
    } //if(lirNode->a)
    
    std::cout << std::format("  jmp .L.return.{}\n", funcname);
    break;
  case LIR::LirKind::LIR_BR:
    if(is_imm(lirNode->b)){
      if(lirNode->b->imm == 0){
	std::cout << std::format("  jmp .L{}\n", lirNode->bb2->label);
      } else {
	std::cout << std::format("  jmp .L{}\n", lirNode->bb1->label);
      }
    } else {      
      std::cout << std::format("  test {}, {}\n", regs[b], regs[b]);
      std::cout << std::format("  je .L{}\n", lirNode->bb2->label);
      std::cout << std::format("  jmp .L{}\n", lirNode->bb1->label);
    }
    break;
  case LIR::LirKind::LIR_JMP:
    if(lirNode->bbarg){
      if(is_imm(lirNode->bbarg)){
	if(is_int32(lirNode->bbarg)){
	  std::cout << std::format("  mov {}, {}\n", regs[lirNode->bb1->param->rn], lirNode->bbarg->imm);
	} else {
	  std::cout << std::format("  movabsq {}, {}\n", regs[lirNode->bb1->param->rn], lirNode->bbarg->imm);
	}
      } else {	
	std::cout << std::format("  mov {}, {}\n", regs[lirNode->bb1->param->rn], regs[lirNode->bbarg->rn]);
      }
    } //if(lirNode->bbarg)
    std::cout << std::format("  jmp .L{}\n", lirNode->bb1->label);
    break;
  case LIR::LirKind::LIR_FUNCALL: {
    
    for(int i = 0; i < lirNode->args.size(); i++){
      if(is_imm(lirNode->args[i]) && is_int32(lirNode->args[i])){
	std::cout << std::format("  mov {}, {}\n", argregs[i], lirNode->args[i]->imm);
      } else {
	if(argregs[i] != regs[lirNode->args[i]->rn])
	  std::cout << std::format("  mov {}, {}\n", argregs[i], regs[lirNode->args[i]->rn]);
      }
    }
    
    const bool is_contained = funcname_to_reg_pressure.contains(lirNode->funcName);
    std::stack<std::string> pushed_reg;
    if(is_contained){
      const int reg_pressure = funcname_to_reg_pressure[lirNode->funcName];      
      if(reg_pressure == 0){
	std::cout << "  push r10\n";
	pushed_reg.push("r10");
      } else if(reg_pressure >= 1){
	std::cout << "  push r10\n";
	std::cout << "  push r11\n";
	pushed_reg.push("r10");
	pushed_reg.push("r11");
      }
    } else {
      std::cout << "  push r10\n";
      std::cout << "  push r11\n";
      pushed_reg.push("r10");
      pushed_reg.push("r11");
    }

    std::cout << "  xor rax, rax\n";
    std::cout << std::format("  call {}\n", lirNode->funcName);

    for(; !pushed_reg.empty(); pushed_reg.pop()){
      std::cout << std::format("  pop {}\n", pushed_reg.top());
    }    
    break;
  }
  case LIR::LirKind::LIR_PTR_ADD: {    
    const int size = lirNode->type_base_size;
    if(size == 1){
      if(is_imm(lirNode->b) && is_int32(lirNode->b)){
	std::cout << std::format("  add {}, {}\n", regs[d], lirNode->b->imm);
      } else {
	std::cout << std::format("  add {}, {}\n", regs[d], regs[b]);
      }
    } else if(size == 2 || size == 4 || size == 8){
      if(is_imm(lirNode->b) && is_int32(lirNode->b)){
	std::cout << std::format("  add {}, {}\n", regs[d], lirNode->b->imm * size);
      } else {
	std::cout << std::format("  lea {}, [{}+{}*{}]\n",
				 regs[d], regs[d], regs[b], size);
      }
    } else {
      if(is_imm(lirNode->b) && is_int32(lirNode->b)){
	std::cout << std::format("  add {}, {}\n", regs[d], lirNode->b->imm * lirNode->type_base_size);
      } else {
	/*
	std::cout << std::format("  imul {}, {}\n", regs[b], lirNode->type_base_size);
	std::cout << std::format("  add {}, {}\n", regs[d], regs[b]);
	*/
	assert(false && "This case should not be reached. PTR_ADD must be decompose in this case.");
      }
    }
    break;
  }
  case LIR::LirKind::LIR_PTR_SUB: {    
    const int size = lirNode->type_base_size;
    if(size == 1){
      if(is_imm(lirNode->b) && is_int32(lirNode->b)){
	std::cout << std::format("  sub {}, {}\n", regs[d], lirNode->b->imm);
      } else {
	std::cout << std::format("  sub {}, {}\n", regs[d], regs[b]);
      }
    } else if(size == 2 || size == 4 || size == 8){
      if(is_imm(lirNode->b) && is_int32(lirNode->b)){
	std::cout << std::format("  sub {}, {}\n", regs[d], lirNode->b->imm * size);
      } else {
	std::cout << std::format("  neg {}\n", regs[b]);
	std::cout << std::format("  lea {}, [{}+{}*{}]\n",
				 regs[d], regs[d], regs[b], size);
	std::cout << std::format("  neg {}\n", regs[b]);
      }
    } else {
      if(is_imm(lirNode->b) && is_int32(lirNode->b)){
	std::cout << std::format("  sub {}, {}\n", regs[d], lirNode->b->imm * lirNode->type_base_size);
      } else {
	/*
	std::cout << std::format("  imul {}, {}\n", regs[b], lirNode->type_base_size);
	std::cout << std::format("  sub {}, {}\n", regs[d], regs[b]);
	*/
	assert(false && "This case should not be reached. PTR_SUB must be decompose in this case.");
      }
    }
    break;
  }
  case LIR::LirKind::LIR_PTR_DIFF: {
    const int size = lirNode->type_base_size;
    std::cout << std::format("  sub {}, {}\n", regs[d], regs[b]);
    if(size == 1){
      ;
    } else if(size == 2){
      std::cout << std::format("  sar {}, 1\n", regs[d]);
    } else if(size == 4){
      std::cout << std::format("  sar {}, 2\n", regs[d]);
    } else if(size == 8){
      std::cout << std::format("  sar {}, 3\n", regs[d]);
    } else {
      std::cout << std::format("  mov rax, {}\n", regs[d]);
      std::cout << "  cqo\n";
      std::cout << std::format("  mov {}, {}\n", regs[/*b*/d], lirNode->type_base_size);
      std::cout << std::format("  idiv {}\n", regs[/*b*/d]);
      std::cout << std::format("  mov {}, rax\n", regs[d]);
    }
    break;
  }
  case LIR::LirKind::LIR_BITOR: {
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      std::cout << std::format("  or {}, {}\n", regs[d], lirNode->b->imm);
    } else {
      std::cout << std::format("  or {}, {}\n", regs[d], regs[b]);
    }
    break;
  }
  case LIR::LirKind::LIR_BITXOR: {
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      std::cout << std::format("  xor {}, {}\n", regs[d], lirNode->b->imm);
    } else {
      std::cout << std::format("  xor {}, {}\n", regs[d], regs[b]);
    }
    break;
  }
  case LIR::LirKind::LIR_BITAND: {
    if(is_imm(lirNode->b) && is_int32(lirNode->b)){
      std::cout << std::format("  and {}, {}\n", regs[d], lirNode->b->imm);
    } else {
      std::cout << std::format("  and {}, {}\n", regs[d], regs[b]);
    }
    break;
  }
  case LIR::LirKind::LIR_CAST: {
    truncate(lirNode);
    break;
  }
  } //switch
}

  static void print_literal(const std::string& literal){
    std::string out;
    out.reserve(literal.size());
    for(char c: literal){
      switch(c){
      case '\n': out += "\\n"; break;
      case '\t': out += "\\t"; break;
      case '\r': out += "\\r"; break;
      case '\\': out += "\\\\"; break;
      case '\'': out += "\\\'"; break;
      case '\"': out += "\\\""; break;
      case '\v': out += "\\v"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\a': out += "\\a"; break;	
      case '\?': out += "\\\?"; break;
      default:
	if(c < 32 || c >= 127){
	  char buf[8];
	  std::snprintf(buf, sizeof(buf), "\\%03o", c);
	  out += buf;
	} else {
	  out += c;
	}
	break;
      }
    }
    std::cout << "  .string \"" << out << "\"\n";
  }

  static void emit_data(const std::unique_ptr<LIR::Program>& prog){
    std::cout << ".bss\n";

    for(const auto& gvar: prog->globalVars){
      if(gvar->isLiteral || !gvar->initializer.empty()){
	continue;
      }      
      std::cout << std::format(".align {}\n", gvar->type->align);
      std::cout << std::format("{}:\n", gvar->name);
      std::cout << std::format("  .zero {}\n", gvar->type->size);
    }

    std::cout << ".data\n";
    for(const auto& gvar: prog->globalVars){
      if(gvar->isLiteral){	
	std::cout << std::format(".align {}\n", gvar->type->align);
	std::cout << std::format("{}:\n", gvar->name);
	print_literal(gvar->literal);
      }

      if(!gvar->initializer.empty()){	
	std::cout << std::format(".align {}\n", gvar->type->align);
	std::cout << std::format("{}:\n", gvar->name);
	for(const auto& init: gvar->initializer){
	  if(!init->label.empty()){
	    std::cout << std::format("  .quad {}{:+}\n", init->label, init->addend);
	  }
	  else if(init->size == 1){
	    std::cout << std::format("  .byte {}\n", init->val);
	  } else {	    
	    std::cout << std::format("  .{}byte {}\n", init->size, init->val);
	  }
	} //for init
      } //if !gvar->initializer.empty()
    } //for [name, gvar]
  }
  
  static void emit_text(const std::unique_ptr<LIR::Program>& prog, bool opt){
  std::cout << ".text\n";
  funcname_to_reg_pressure = prog->funcname_to_reg_pressure;
  for(const auto& fn: prog->fns){    
    std::cout << std::format(".global {}\n{}:\n", fn->name, fn->name);
    funcname = fn->name;

    //calculate stack size
    int offset = 0;
    for(const auto& lvar: fn->localVars){
      offset = Lunaria::align_to(offset, lvar->type->align);
      offset += lvar->type->size;
      lvar->offset = offset;
    }
    /*
    for(auto& node: fn->spilled_reg){
      offset = Lunaria::align_to(offset, node->type_size);
      offset += node->type_size;
      node->offset = offset;
    }
    */
    const int need_push = (fn->max_reg_pressure-2 < 0) ? 0 : fn->max_reg_pressure-1;
    
    //16 byte alignment
    fn->stackSize = Lunaria::align_to(offset, 16);
    if(need_push % 2 == 1){
      fn->stackSize += 8;
    }
    
    //prologue
    std::cout << "  push rbp\n"
	      << "  mov rbp, rsp\n";
    if(fn->stackSize != 0)
      std::cout << "  sub rsp, " << fn->stackSize << '\n';
    
    std::stack<std::string> pushed_reg;
    for(int i = 2; i < 2+need_push; i++){
      if(opt){
	std::cout << std::format("  push {}\n", regs[i+7]);
	pushed_reg.push(regs[i+7]);
      } else {
	std::cout << std::format("  push {}\n", regs[i]);
	pushed_reg.push(regs[i]);
      }
    }

    //generate code
    for(const auto& bb: fn->bbs){
      std::cout << std::format(".L{}:\n", bb->label);
      for(const auto& lirNode: bb->insts){
	gen(lirNode);
      }
    }
    
    //epilogue
    std::cout << ".L.return." << funcname << ":\n";    
    for(; !pushed_reg.empty(); pushed_reg.pop()){
      std::cout << std::format("  pop {}\n", pushed_reg.top());
    }
    std::cout << "  mov rsp, rbp\n"
	      << "  pop rbp\n"
	      << "  ret\n";
  } //for fn
}

  void set_registers(bool opt){
    if(opt){
      regs8 = {"al", "dil", "sil", "dl", "cl", "r8b", "r9b",
	      "r10b", "r11b", "bl", "r12b", "r13b", "r14b", "r15b"};
      regs16 = {"ax", "di", "si", "dx", "cx", "r8w", "r9w",
		"r10w", "r11w", "bx", "r12w", "r13w", "r14w", "r15w"};
      regs32 = {"eax", "edi", "esi", "edx", "ecx", "r8d", "r9d",
		"r10d", "r11d", "ebx", "r12d", "r13d", "r14d", "r15d"};
      regs = {"rax", "rdi", "rsi", "rdx", "rcx", "r8", "r9",
	      "r10", "r11", "rbx", "r12", "r13", "r14", "r15"};
    } else {
      regs8 = {"r10b", "r11b", "bl", "r12b", "r13b", "r14b", "r15b"};
      regs16 = {"r10w", "r11w", "bx", "r12w", "r13w", "r14w", "r15w"};
      regs32 = {"r10d", "r11d", "ebx", "r12d", "r13d", "r14d", "r15d"};
      regs = {"r10", "r11", "rbx", "r12", "r13", "r14", "r15"};
    }
  }

  void gen_x86_64(const std::unique_ptr<LIR::Program>& prog, bool opt){
    set_registers(opt);
    std::cout << ".intel_syntax noprefix\n";
    emit_data(prog);
    emit_text(prog, opt);
  }

} //namespace Lunaria::CodeGen
