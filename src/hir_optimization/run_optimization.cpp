#include "../lunaria.hpp"
#include "loop_inversion.hpp"

namespace Lunaria::HIR::Optimizer {
  void optimize(ProgramPtr& prog,
		bool opt){
    if(opt){
      for(auto& fn: prog->fns){
	loop_inversion(fn);
      }
    }
    return;
  }
} //namespace Lunaria::HIR::Optimizer
