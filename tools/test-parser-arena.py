"""Exercise the production parser arena with sanitizers on the host."""
from pathlib import Path
import subprocess
import tempfile

patch = (Path(__file__).parent / 'godot-parser-arena.patch').read_text()
added = '\n'.join(line[1:] for line in patch.splitlines() if line.startswith('+') and not line.startswith('+++'))
start = added.index('Vector<uint8_t *> node_blocks;')
end = added.index('\n\t}', added.index('return node;', start)) + len('\n\t}')
arena = added[start:end]
source = r'''
#include <vector>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cassert>
#include <new>
template<class T> struct Vector : std::vector<T> {};
void *memalloc(size_t n) { auto p=std::malloc(n); assert(p); return p; }
static int live;
struct Node { Node *next=nullptr; Node(){++live;} virtual ~Node(){--live;} };
struct Small : Node { uint64_t value=0x12345678; };
struct alignas(std::max_align_t) Large : Node { char storage[300]{}; std::vector<int> data{1,2,3}; };
struct Parser {
''' + arena + r'''
Node *list=nullptr;
template<class T> void add() {
  auto p=create_node<T>();
  assert(reinterpret_cast<uintptr_t>(p)%alignof(T)==0);
  p->next=list; list=p;
}
~Parser() {
  while(list) { auto p=list; list=p->next; p->~Node(); }
  for(auto block:node_blocks) std::free(block);
}
};
int main() {
  for(int round=0; round<3; ++round) {
    { Parser p;
      for(int i=0;i<50000;++i) { p.add<Small>(); p.add<Large>(); }
      assert(live==100000);
      assert(p.node_blocks.size()*4096 < 50000*(sizeof(Small)+sizeof(Large))*1.2+4096);
    }
    assert(live==0);
  }
}
'''
with tempfile.TemporaryDirectory() as tmp:
    path = Path(tmp)
    (path/'test.cpp').write_text(source)
    subprocess.run(['g++', '-std=c++17', '-fsanitize=address,undefined', '-g', str(path/'test.cpp'), '-o', str(path/'test')], check=True)
    subprocess.run([str(path/'test')], check=True)
print('PASS 300000 mixed nodes, alignment, virtual destructors, release, ASan and UBSan')
