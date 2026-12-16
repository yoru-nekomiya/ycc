#include "../lunaria.hpp"

namespace Lunaria::HIR::Optimizer {
  void loop_inversion(FunctionPtr& fn){
    for(auto iter = fn->body.begin(); iter != fn->body.end(); ++iter){
      auto node = *iter;
      if(node->kind == HirKind::HIR_FOR){
	/*
	  for(init; cond; inc) stmt;
	  -->
	  {
	    init;
	    if(cond)
	      do {
	        stmt;
	      } while(inc; cond);	    
	  }
	 */
	std::cerr << "HIR_FOR ast_id = " << node->ast_id << "\n";
	auto blockNode = new_node(HirKind::HIR_BLOCK);
	if(node->init) blockNode->body.push_back(node->init);
	if(node->cond){
	  auto ifNode = new_node(HirKind::HIR_IF);
	  ifNode->cond = node->cond;
	
	  auto doWhileNode = new_node(HirKind::HIR_DO_WHILE, node->ast_id);
	  auto blockNode_inside = new_node(HirKind::HIR_BLOCK);
	  blockNode_inside->body.push_back(node->then);
	  doWhileNode->then = blockNode_inside;

	  auto blockNode_cond = new_node(HirKind::HIR_BLOCK);
	  if(node->inc) blockNode_cond->body.push_back(node->inc);
	  blockNode_cond->body.push_back(node->cond);
	  doWhileNode->cond = blockNode_cond;

	  ifNode->then = doWhileNode;
	  blockNode->body.push_back(ifNode);
	} //if(node->cond)
	else {
	  /*
	    {
	      init;	    
	      do {
	        stmt;
	      } while(inc);	    
	    }
	   */
	  auto doWhileNode = new_node(HirKind::HIR_DO_WHILE, node->ast_id);
	  auto blockNode_inside = new_node(HirKind::HIR_BLOCK);
	  blockNode_inside->body.push_back(node->then);
	  doWhileNode->then = blockNode_inside;	  
	  doWhileNode->cond = node->inc ? node->inc : new_num(1);

	  blockNode->body.push_back(doWhileNode);
	}

	iter = fn->body.erase(iter);
	iter = fn->body.insert(iter, blockNode);
	
      } //if HirKind::HIR_FOR
      else if(node->kind == HirKind::HIR_WHILE){
	/*
	  while(cond) stmt;
	  -->
	  if(cond)
	    do {
	      stmt;
	    } while(cond);	  
	 */
	std::cerr << "HIR_WHILE ast_id = " << node->ast_id << "\n";
	auto ifNode = new_node(HirKind::HIR_IF);
	ifNode->cond = node->cond;

	auto doWhileNode = new_node(HirKind::HIR_DO_WHILE, node->ast_id);
	auto blockNode_inside = new_node(HirKind::HIR_BLOCK);
	blockNode_inside->body.push_back(node->then);
	doWhileNode->then = blockNode_inside;
	doWhileNode->cond = node->cond;

	ifNode->then = doWhileNode;

	iter = fn->body.erase(iter);
	iter = fn->body.insert(iter, ifNode);
	
      } //if HirKind::HIR_WHILE
    } //for node
  }
} //namespace Lunaria::HIR::Optimizer
