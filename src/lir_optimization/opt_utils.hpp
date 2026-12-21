#ifndef OPT_UTILS_HPP
#define OPT_UTILS_HPP

#include "../lunaria.hpp"
#include "../util.hpp"

namespace Lunaria::LIR::Optimizer {
  bool optimize_bb(const BasicBlockPtr& bb);
  bool optimize_fn(const FunctionPtr& fn);
  bool merge_basic_block(const FunctionPtr& fn);
  void constructCFGs(const ProgramPtr& prog);
  void printCFGs(const ProgramPtr& prog,
		 const std::string& filename);
  LirNodePtr make_node(LirKind k,
		       const LirNodePtr& d,
		       const LirNodePtr& a,
		       const LirNodePtr& b);
  LirNodePtr make_imm_node(int64_t imm);
  bool is_binary_opcode(LirKind k);

  template <std::integral T>
  bool is_abs_power_of_two(T n){
    // 0 は2の冪乗ではない
    if(n == 0) return false;
    
    // 負の最小値 (INT_MINなど) の絶対値は、正の最大値 (INT_MAX) を超えるため
    // 安全に扱うために符号なし型 (std::make_unsigned_t<T>) にキャストする
    using U = std::make_unsigned_t<T>;
    
    U abs_n;
    if(n < 0){
      // n が負の場合、2の補数表現での絶対値を計算
      // (単に -n とすると INT_MIN でオーバーフローする可能性があるためキャストが先)
      abs_n = static_cast<U>(0) - static_cast<U>(n);
    } else {
      abs_n = static_cast<U>(n);
    }
    
    // C++20: 立っているビットが1つだけなら true
    return std::has_single_bit(abs_n);
  }
  
  template <std::integral T>
  int get_log2(T n){
    assert(n != 0);
    using U = std::make_unsigned_t<T>;
    return std::countr_zero(static_cast<U>(n));
  }
  
  struct LirSharedPtrHash {
    size_t operator()(const LirNodePtr& p) const {
      return std::hash<int>()(p->vn);
    }
  };

  struct LirSharedPtrEqual {
    bool operator()(const LIR::LirNodePtr& lhs, const LIR::LirNodePtr& rhs) const {
      if (lhs == rhs) return true;       // アドレスが同じ（または共にnullptr）なら当然等しい
      if (!lhs || !rhs) return false;    // 片方だけ nullptr なら等しくない
      return lhs->vn == rhs->vn;         // vn の値を比較
    }
  };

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


  class BitVector {
  private:
    std::vector<bool> bits;
    
  public:
    explicit BitVector(std::size_t size = 0, bool init_val = false)
      : bits(size, init_val) {}
    
    BitVector(const BitVector& rhs) = default;
    BitVector(BitVector&& rhs) noexcept = default;
    BitVector& operator=(const BitVector& rhs) = default;
    BitVector& operator=(BitVector&& rhs) noexcept = default;
    
    std::size_t size() const { return bits.size(); }
    
    void set(std::size_t idx, bool val){
      bits[idx] = val;
    }
    
    bool get(std::size_t idx) const {
      return bits[idx];
    }

    void clear_all(){
      bits.assign(bits.size(), false);
    }

    void dump_bits(std::ostream& os = std::cerr) const {
        os << "[";
        for (std::size_t i = 0; i < bits.size(); ++i){
            os << (bits[i] ? '1' : '0');
        }
        os << "]";
    }
    
    // (A | B)
    BitVector operator+(const BitVector& rhs) const {
      BitVector res(bits.size());
      for (std::size_t i = 0; i < bits.size(); ++i) {
	res.bits[i] = bits[i] | rhs.bits[i];
      }
      return res;
    }
    
    // (A & B)
    BitVector operator*(const BitVector& rhs) const {
      BitVector res(bits.size());
      for (std::size_t i = 0; i < bits.size(); ++i) {
	res.bits[i] = bits[i] & rhs.bits[i];
      }
      return res;
    }
    
    // (A - B) -> (A & ~B)
    BitVector operator-(const BitVector& rhs) const {
      BitVector res(bits.size());
      for (std::size_t i = 0; i < bits.size(); ++i) {
	res.bits[i] = bits[i] & !rhs.bits[i];
      }
      return res;
    }
    
    // ~A
    BitVector operator~() const {
      BitVector res(bits.size());
      for (std::size_t i = 0; i < bits.size(); ++i) {
	res.bits[i] = !bits[i];
      }
      return res;
    }
    
    bool operator==(const BitVector& rhs) const {
      return bits == rhs.bits;
    }
    
    bool operator!=(const BitVector& rhs) const {
      return bits != rhs.bits;
    }
  };
  
} //namespace Lunaria::LIR::Optimizer

#endif
