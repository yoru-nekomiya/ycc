#include "lazy_code_motion.hpp"
/*
namespace Lunaria::LIR {
  struct BasicBlockSharedPtrHash {      
   size_t operator()(const BasicBlockPtr& p) const { 
     return std::hash<BasicBlock*>()(p.get());    
   }
  };
} //namespace Lunaria::LIR
*/
namespace Lunaria::LIR::Optimizer {
  using WorkSet = std::unordered_set<BasicBlockPtr, BasicBlockSharedPtrHash>;
  /*
  struct LirRhsEqual {
    bool operator()(const ConstLirNodePtr& lhs,
		    const ConstLirNodePtr& rhs) const {
      if (!lhs || !rhs) return lhs == rhs;
      if (lhs->opcode != rhs->opcode) return false;

      if(is_binary_opcode(lhs->opcode)){
	//return (lhs->a == rhs->a) && (lhs->b == rhs->b);
	return (lhs->a->vn == rhs->a->vn) && (lhs->b->vn == rhs->b->vn);
      }
      
      switch (lhs->opcode) {
	// ロード命令: メモリアドレス(b) と アクセスバイト数を比較
      case LirKind::LIR_LOAD:
	//return (lhs->b == rhs->b) && (lhs->type_size == rhs->type_size);
	return (lhs->b->vn == rhs->b->vn) && (lhs->type_size == rhs->type_size);
      case LirKind::LIR_LOAD_STACK:
	return (lhs->type_size == rhs->type_size) && (lhs->lvar->offset == rhs->lvar->offset);
	
	// キャスト命令: 変換元(b) と 変換後の型サイズを比較
      case LirKind::LIR_CAST:
	//return (lhs->b == rhs->b) && (lhs->type_size == rhs->type_size);
	return (lhs->b->vn == rhs->b->vn) && (lhs->type_size == rhs->type_size);
	
      default:	
	return lhs == rhs;
      }
    }
  };
  */
  /*
  struct LirRhsHash {
    std::size_t operator()(const ConstLirNodePtr& node) const {
      if (!node) return 0;
      
      std::size_t h = std::hash<LirKind>()(node->opcode);

      if(is_binary_opcode(node->opcode)){
	//h ^= (std::hash<LirNodePtr>()(node->a) << 1);
	//h ^= (std::hash<LirNodePtr>()(node->b) << 2);
	h ^= (std::hash<int>()(node->a->vn) << 1);
	h ^= (std::hash<int>()(node->b->vn) << 2);
	return h;
      }
      
      switch (node->opcode) {    	
      case LirKind::LIR_LOAD:
      case LirKind::LIR_CAST:
	//h ^= (std::hash<LirNodePtr>()(node->b) << 1);
	h ^= (std::hash<int>()(node->b->vn) << 1);
	h ^= (std::hash<int>()(node->type_size) << 2);
	break;
      case LirKind::LIR_LOAD_STACK:
	h ^= (std::hash<int>()(node->type_size) << 1);
	h ^= (std::hash<int>()(node->lvar->offset) << 2);
	break;
      default:
	h ^= (std::hash<ConstLirNodePtr>()(node) << 1);
	break;
      }
      return h;
    }
  };
  */
  using InstIterator = std::list<LirNodePtr>::iterator;
  
  struct InstructionLocation {
    BasicBlockPtr bb; //The basic block to which this expression belongs
    InstIterator it; //Iterator in the instruction list of "bb"
  };

  struct ExpressionInfo {
    int expr_id;
    LirNodePtr sample_inst;
    LirNodePtr temp;
    
    // プログラム全体で、この式IDが出現する具体的な位置リスト
    std::vector<InstructionLocation> occurrences;
  };

  int global_expr_id = 0;
  std::unordered_map<LirNodePtr, int, LirRhsHash, LirRhsEqual> expr_to_id;
  std::vector<ExpressionInfo> vec_exp_info;

  struct Predicate {
    const size_t size;
    BitVector Transp;    //true
    BitVector NComp;     //false
    BitVector XComp;     //false
    BitVector NdSafe;    //true
    BitVector XdSafe;    //true
    BitVector NuSafe;    //true
    BitVector XuSafe;    //true
    BitVector NEarliest; //false
    BitVector XEarliest; //false
    BitVector NDelayed;  //true
    BitVector XDelayed;  //true
    BitVector NLatest;   //false
    BitVector XLatest;   //false
    BitVector NLive;     //false
    BitVector XLive;     //false
    BitVector NInsert;   //false
    BitVector XInsert;   //false
    BitVector NReplace;  //false
    BitVector XReplace;  //false

    Predicate() = delete;
    Predicate(const Predicate&) = delete;
    Predicate& operator=(const Predicate&) = delete;
    Predicate(Predicate&&) = delete;
    Predicate& operator=(Predicate&&) = delete;
    
    Predicate(std::size_t s):
      size(s),
      Transp(s, true), NComp(s, false), XComp(s, false),
      NdSafe(s, true), XdSafe(s, true),
      NuSafe(s, true), XuSafe(s, true),
      NEarliest(s, false), XEarliest(s, false),
      NDelayed(s, true), XDelayed(s, true),
      NLatest(s, false), XLatest(s, false),
      NLive(s, false), XLive(s, false),
      NInsert(s, false), XInsert(s, false),
      NReplace(s, false), XReplace(s, false)
    {}

    void dump(std::ostream& os = std::cerr) const {
      os << "  Transp: "; Transp.dump_bits(); os << "\n";
      os << "  NComp: "; NComp.dump_bits();
      os << ", XComp: "; XComp.dump_bits(); os << "\n";
      os << "  NdSafe: "; NdSafe.dump_bits();
      os << ", XdSafe: "; XdSafe.dump_bits(); os << "\n";
      os << "  NuSafe: "; NuSafe.dump_bits();
      os << ", XuSafe: "; XuSafe.dump_bits(); os << "\n";
      os << "  NEarliest: "; NEarliest.dump_bits();
      os << ", XEarliest: "; XEarliest.dump_bits(); os << "\n";
      os << "  NDelayed: "; NDelayed.dump_bits();
      os << ", XDelayed: "; XDelayed.dump_bits(); os << "\n";
      os << "  NLatest: "; NLatest.dump_bits();
      os << ", XLatest: "; XLatest.dump_bits(); os << std::endl;
    }
  };
  using BBID = int;
  std::unordered_map<BBID, Predicate> Preds;

  static bool is_target_opcode(LirKind k){
    bool is_target = false;
    //is_target = is_binary_opcode(k);
    is_target = (k == LirKind::LIR_LOAD_STACK);
    return is_target;
  }
  
  static void initialize_expression_info(const FunctionPtr& fn){
    for(const auto& bb: fn->bbs){
      for(auto iter = bb->insts.begin(); iter != bb->insts.end(); iter++){
	const auto inst = *iter;
	//std::cerr << "inst = " << print_lir(inst, false) << std::endl;
	if(is_target_opcode(inst->opcode)){
	  const InstructionLocation inst_loc = {bb, iter};
	  if(expr_to_id.contains(inst)){
	    //found an existing expression
	    const int expr_id = expr_to_id.find(inst)->second;
	    vec_exp_info[expr_id].occurrences.push_back(inst_loc);
	    //std::cerr << "existing expr:" << expr_id << " in bb" << bb->label << " is found:" << print_lir(inst, false) << std::endl;
	  } else {
	    //found a new expression
	    const int expr_id = global_expr_id++;
	    const LirNodePtr temp = new_reg("", /*8*/inst->d->type_size);
	    ExpressionInfo exp_info
	      = {expr_id, inst, temp, {}};

	    //d=a+b --> t=a+b; d=t;
	    /*
	    const auto d = inst->d;
	    inst->d = temp;
	    const auto mov_node = make_node(LirKind::LIR_MOV,
					    d,
					    nullptr,
					    temp);
	    iter = bb->insts.insert(++iter, mov_node);
	    std::cerr << print_lir(mov_node, false) << " is inserted" << std::endl;
	    */
	    exp_info.occurrences.push_back(inst_loc);
	    vec_exp_info.push_back(exp_info);
	    expr_to_id.insert(std::make_pair(inst, expr_id));
	    //std::cerr << "new expr:" << expr_id << " in bb" << bb->label << " is found:" << print_lir(inst, false) << std::endl;
	  } //if
	} //if is_target_opcode
      } //for iter
    } //for bb
    return;
  }

  static void finalize_expression_info(){
    global_expr_id = 0;
    expr_to_id.clear();
    vec_exp_info.clear();
    Preds.clear();
  }

  static void initialize_predicates(const FunctionPtr& fn){
    const int exp_size = global_expr_id;
    for(const auto& bb: fn->bbs){
      //Predicate p(exp_size);
      Preds.try_emplace(bb->label, exp_size);
    } //for bb
    Preds.try_emplace(-1, exp_size);
    Preds.try_emplace(-2, exp_size);
  }

  static int get_expr_id(const LirNodePtr& inst){
    int rlt = -1;
    if(expr_to_id.contains(inst)){
      rlt = expr_to_id.find(inst)->second;
    }
    return rlt;
  }

  static bool is_killed_by(std::size_t i, const LirNodePtr& inst){
    //Check whether the i-th expression is killed by inst
    bool rlt = false;
    const auto use = vec_exp_info[i].sample_inst->Uses();    
    const auto def = inst->Defs();

    if(vec_exp_info[i].sample_inst->opcode == LirKind::LIR_LOAD_STACK){
      const int os = vec_exp_info[i].sample_inst->lvar->offset;
      if(inst->opcode == LirKind::LIR_STORE_STACK
	 || inst->opcode == LirKind::LIR_STORE_ARG){
	if(os == inst->lvar->offset) rlt = true;
      }
      if(inst->opcode == LirKind::LIR_STORE
	 || inst->opcode == LirKind::LIR_FUNCALL) rlt = true;
    } //if LIR_LOAD_STACK
    
    return rlt;
  }
  
  static void compute_local_predicate(const ConstFunctionPtr& fn){
    //Compute Transp, NComp, XComp for each bb
    for(const auto& bb: fn->bbs){
      const BBID bbid = bb->label;
      Predicate& pred = Preds.at(bbid);
      const std::size_t size = pred.size;
      BitVector killed(size);
      BitVector available(size);
      /*
      bool killed = false;
      bool available = false;
      bool anticipated = false;
      */      
      for(const auto& inst: bb->insts){
	const int expr_id = get_expr_id(inst);
	if(expr_id != -1){
	  /*
	  if(!killed && !anticipated){
	    anticipated = true;
	    pred.NComp = true;
	  } //if
	  */
	  if(!killed.get(expr_id) && !pred.NComp.get(expr_id)){
	    pred.NComp.set(expr_id, true);
	  }
	  //available = true;
	  available.set(expr_id, true);
	} //if expr_id != -1
	/*
	if(false){
	  //Case when inst is modification
	  killed = true;
	  available = false;
	} //if
	*/
	for(std::size_t i = 0; i < size; i++){
	  if(is_killed_by(i, inst)){
	    //i-th is killed by inst
	    pred.Transp.set(i, false);
	    available.set(i, false);
	    killed.set(i, true);
	  } //if
	} //for i	
      } //for inst

      pred.XComp = available * killed;
      /*
      if(available && killed){
	pred.XComp = true;
      }

      if(killed){
	pred.Transp = false;
      }
      */
    } //for bb
    return;
  }

  static void compute_dataflow_equation(const FunctionPtr& fn){
    //NdSafe(B) = NComp(B) | {Transp(B) & XdSafe(B)}
    //XdSafe(B) = XComp(B) | { false (if B is the end node)
    //                       { & NdSafe(S) (otherwise)
    const auto topo = fn->get_topological_sort();
    const auto rev_topo = fn->get_reverse_topological_sort();
    {
      auto worklist = rev_topo;
      WorkSet workset(worklist.begin(), worklist.end());      
      while(!worklist.empty()){
	const auto bb = worklist.front();
	worklist.pop_front();
	workset.erase(bb);

	Predicate& p = Preds.at(bb->label);
	BitVector NdSafe_old = p.NdSafe;
	
	if(bb->is_end_node){
	  p.XdSafe.clear_all();
	} else if(bb->is_start_node){
	  p.XdSafe.clear_all();
	}
	else {
	  BitVector NdSafe_succ(p.size, true);
	  for(const auto succ: bb->succ){
	    NdSafe_succ = NdSafe_succ * Preds.at(succ->label).NdSafe;
	  }
	  p.XdSafe = p.XComp + NdSafe_succ;
	}
	p.NdSafe = p.NComp + (p.Transp * p.XdSafe);
	
	//Compare the previous NdSafe with the current NdSafe
	if(NdSafe_old != p.NdSafe){
	  for(const auto& p: bb->pred){
	    if(!workset.contains(p)){
	      worklist.push_back(p);
	      workset.insert(p);
	    }
	  }
	}      
      } //while
    } //Down-Safe
    
    //NuSafe(B) = { false (if B is the start node)
    //            { & {XComp(P) | XuSafe(P)} (otherwise)
    //XuSafe(B) = Transp(B) & {NComp(B) | NuSafe(B)}
    {
      auto worklist = topo;
      WorkSet workset(worklist.begin(), worklist.end());
      
      while(!worklist.empty()){
	const auto bb = worklist.front();
	worklist.pop_front();
	workset.erase(bb);
	
	Predicate& p = Preds.at(bb->label);
	BitVector XuSafe_old = p.XuSafe;
	if(bb->is_start_node){
	  p.NuSafe.clear_all();
	} else if(bb->is_end_node){
	  p.NuSafe.clear_all();
	}
	else {
	  BitVector NuSafe_pred(p.size, true);
	  for(const auto pred: bb->pred){
	    NuSafe_pred = NuSafe_pred * (Preds.at(pred->label).XComp + Preds.at(pred->label).XuSafe);
	  }
	  p.NuSafe = NuSafe_pred;
	}
	p.XuSafe = p.Transp * (p.NComp + p.NuSafe);

	if(XuSafe_old != p.XuSafe){
	  for(const auto& s: bb->succ){
	    if(!workset.contains(s)){
	      worklist.push_back(s);
	      workset.insert(s);
	    }
	  }
	} //if
      } //while
    } //Up-Safe
    
    //NEarliest(B) = NdSafe(B) & &!{XuSafe(P) | XdSafe(P)}
    //XEarliest(B) = XdSafe(B) & !Transp(B)
    {
      for(const auto& bb: topo){
	Predicate& p = Preds.at(bb->label);
	BitVector NEarliest_pred(p.size, true);
	for(const auto pred: bb->pred){
	  NEarliest_pred = NEarliest_pred * ~(Preds.at(pred->label).XuSafe + Preds.at(pred->label).XdSafe);
	}
	p.NEarliest = p.NdSafe * NEarliest_pred;
	p.XEarliest = p.XdSafe * ~p.Transp;
      } //for bb
    } //Earliest

    //NDelayed(B) = NEarliest(B) | { false (if B is the start node)
    //                             { & {XDelayed(P) & !XComp(P)}
    //XDelayed(B) = XEarliest(B) | {NDelayed(B) & !NComp(B)}
    {
      auto worklist = topo;
      WorkSet workset(worklist.begin(), worklist.end());
      
      while(!worklist.empty()){
	const auto bb = worklist.front();
	worklist.pop_front();
	workset.erase(bb);

	Predicate& p = Preds.at(bb->label);
	BitVector XDelayed_old = p.XDelayed;
	if(bb->is_start_node){
	  p.NDelayed.clear_all();
	} else {
	  BitVector NDelayed_pred(p.size, true);
	  for(const auto pred: bb->pred){
	    NDelayed_pred = NDelayed_pred * (Preds.at(pred->label).XDelayed * ~Preds.at(pred->label).XComp);
	  }
	  p.NDelayed = p.NEarliest + NDelayed_pred;
	}
	p.XDelayed = p.XEarliest + (p.NDelayed * ~p.NComp);

	if(XDelayed_old != p.XDelayed){
	  for(const auto& s: bb->succ){
	    if(!workset.contains(s)){
	      worklist.push_back(s);
	      workset.insert(s);
	    }
	  }
	} //if
      } //while
    } //Delayed

    //NLatest(B) = NDelayed(B) & NComp(B)
    //XLatest(B) = XDelayed(B) & {XComp(B) | |!NDelayed(S)}
    {
      for(const auto& bb: topo){
	Predicate& p = Preds.at(bb->label);
	p.NLatest = p.NDelayed * p.NComp;

	BitVector XLatest_succ(p.size, false);
	for(const auto succ: bb->succ){
	  XLatest_succ = XLatest_succ + ~Preds.at(succ->label).NDelayed;
	}
	p.XLatest = p.XDelayed * (p.XComp + XLatest_succ);
      } //for bb
    } //Latest

    {
      auto worklist = rev_topo;
      WorkSet workset(worklist.begin(), worklist.end());      
      while(!worklist.empty()){
	const auto bb = worklist.front();
	worklist.pop_front();
	workset.erase(bb);
	
	Predicate& p = Preds.at(bb->label);
	BitVector NLive_old = p.NLive;
	p.NLive = (p.XComp + p.XLive) * ~p.XLatest;
	if(bb->is_end_node){
	  p.XLive.clear_all();
	} else {
	  BitVector XLive_succ(p.size, false);
	  for(const auto succ: bb->succ){
	    XLive_succ = XLive_succ + ((Preds.at(succ->label).NComp + Preds.at(succ->label).NLive) * ~Preds.at(succ->label).NLatest);
	  }
	  p.XLive = XLive_succ;
	}
      } //while
    } //Live

    {
      for(const auto& bb: topo){
	Predicate& p = Preds.at(bb->label);
	p.NInsert = p.NLatest * p.NLive;
	p.XInsert = p.XLatest * p.XLive;
	p.NReplace = p.NComp * (p.NInsert + ~p.NLatest);
	p.XReplace = p.XComp * (p.XInsert + ~p.XLatest);
      } //for bb
    } //Insert and Replace
    
    for(const auto& bb: topo){
	Predicate& p = Preds.at(bb->label);
	std::cerr << "bb " << bb->label << ": \n";
	p.dump();
    }
    
    return;
  }

  static bool is_unnecessary_motion(std::size_t i, const ConstFunctionPtr& fn){
    bool is_unnecessary = true;
    for(const auto& bb: fn->bbs){
      const Predicate& p = Preds.at(bb->label);
      if(p.NComp.get(i) != p.NLatest.get(i)){
	is_unnecessary = false;
	break;
      }
    } //for bb
    return is_unnecessary;
  }

  static bool perform_code_motion(const FunctionPtr& fn){
    bool changed = false;
    for(std::size_t i = 0; i < vec_exp_info.size(); i++){
      //Check if the code motion for the i-th expression is necessary or not.
      if(is_unnecessary_motion(i, fn)){
	std::cerr << i << "-th code motion is unnecessary" << std::endl;
	continue;
      }

      //Replace the i-th expression with a temporary variable "t":
      //d=a+b; --> t=a+b; d=t;
      LirNodePtr inst_temp = nullptr;
      for(auto& inst_loc: vec_exp_info[i].occurrences){
	const auto inst = *(inst_loc.it);
	std::cerr << "inst is " << print_lir(inst, false) << std::endl;
	const auto d = inst->d;
	inst->d = vec_exp_info[i].temp; //d=a+b --> t=a+b
	if(!inst_temp) inst_temp = inst;
	const auto mov_node = make_node(LirKind::LIR_MOV,
					d, nullptr, vec_exp_info[i].temp);
	mov_node->lvar = d->lvar;
	/*
	  v100 <- load
	  ---
	  v567 <- load
	  v100 <- v567
	  ---
	  v575 <- load
	  v567 <- v575
	  v100 <- v567
	 */
	
	inst_loc.it = inst_loc.bb->insts.insert(++inst_loc.it, mov_node);
	std::cerr << "insert " << print_lir(*inst_loc.it, false) << " in bb " << inst_loc.bb->label << std::endl;
      } //for inst_loc

      if(!inst_temp){
	std::cerr << "inst_temp is nullptr" << std::endl;
	exit(1);
      }      
      
      for(const auto& bb: fn->bbs){
	const Predicate& p = Preds.at(bb->label);

	if(p.NComp.get(i)){
	  //Delete the first t=a+b from this block
	  for(auto iter = bb->insts.begin(); iter != bb->insts.end(); iter++){
	    auto inst = *iter;
	    if(LirRhsEqual()(inst, inst_temp)){
	      std::cerr << "delete " << print_lir(*iter, false) << " in bb " << bb->label << std::endl;
	      iter = bb->insts.erase(iter);
	      break;
	    }
	  } //for iter
	} //if(p.NComp.get(i))
	
	//Insert t=a+b into Latest program points
	if(p.NLatest.get(i)){
	  //Insert t=a+b into the first point of this block
	  const auto clone_temp = inst_temp->clone();
	  const auto iter = bb->insts.insert(bb->insts.begin(), /*inst_temp*/clone_temp);
	  changed = true;
	  std::cerr << "insert " << print_lir(*iter, false) << " into the first of bb " << bb->label << std::endl;
	} //if NLatest
	if(p.XLatest.get(i)){
	  if(p.XComp.get(i)) continue;
	  if(bb->insts.empty()){
	    std::cerr << "bb is empty" << std::endl;
	    exit(1);
	  }

	  //Insert t=a+b at the end of this block
	  std::list<LirNodePtr>::iterator last = --bb->insts.end();
	  std::cerr << "last = " << print_lir(*last, false) << std::endl;
	  if((*last)->opcode == LirKind::LIR_BR
	     || (*last)->opcode == LirKind::LIR_JMP){
	    const auto clone_temp = inst_temp->clone();
	    const auto iter = bb->insts.insert(last, /*inst_temp*/clone_temp);
	    changed = true;
	    std::cerr << "insert " << print_lir(*iter, false) << " into the end of bb " << bb->label << std::endl;
	  } //if BR || JMP
	} //if XLatest
	
      } //for bb
    } //for i
    return changed;
  }
  
  bool lazy_code_motion(const FunctionPtr& fn){
    initialize_expression_info(fn);
    initialize_predicates(fn);
    compute_local_predicate(fn);
    compute_dataflow_equation(fn);
    const bool changed = perform_code_motion(fn);
    finalize_expression_info();
    std::cerr << "lcm is done" << std::endl;
    return changed;
  }
  
} //namespace Lunaria::LIR::Optimizer
