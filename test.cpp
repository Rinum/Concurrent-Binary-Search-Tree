//Correctness tests. Aborts on the first failure.
#include <cstdio>
#include <cstdlib>
#include <random>
#include <set>
#include <stdexcept>

#include "ctree.cpp"
#include "locked_tree.h"

#define CHECK(x) do { if(!(x)){ printf("FAILED line %d: %s\n", __LINE__, #x); fflush(stdout); abort(); } } while(0)

//Walks the partitions in key order and counts them.
static void collect(const Tree<int>* t, std::vector<int>& out, int& partitions){
  if(!t) return;
  partitions++;
  collect(t->pL, out, partitions);
  size_t before = out.size();
  std::vector<const Node<int>*> path;
  const Node<int>* n = t->pRoot;
  while(n || !path.empty()){
    while(n){ path.push_back(n); n = n->pL; }
    n = path.back(); path.pop_back();
    out.push_back(n->data);
    n = n->pR;
  }
  CHECK(out.size() - before == t->nodes);
  collect(t->pR, out, partitions);
}

//The whole structure, read in order, must be exactly the expected sorted keys.
static int finish(CTree<int>& T, const std::set<int>& expected){
  T.stop();
  std::vector<int> found;
  int partitions = 0;
  collect(T.partitions(), found, partitions);
  CHECK(found == std::vector<int>(expected.begin(), expected.end()));
  return partitions;
}

//every answer compared with std::set
static void againstSet(unsigned seed, size_t maxNodes, int maxPartitions, int range, int ops){
  std::mt19937 rng(seed);
  CTree<int> T(maxNodes, maxPartitions);
  LockedTree<int> L;
  std::set<int> S;
  for(int i=0;i<ops;i++){
    int k = rng()%range;
    bool e, a, l;
    switch(rng()%3){
    case 0: e = S.insert(k).second; a = T.insert(k); l = L.insert(k); break;
    case 1: e = S.count(k) > 0; a = T.search(k); l = L.search(k); break;
    default: e = S.erase(k) > 0; a = T.destroy(k); l = L.destroy(k);
    }
    CHECK(a == e);
    CHECK(l == e);
  }
  CHECK(finish(T, S) <= maxPartitions);
}

//several threads at once, each with its own keys, so every answer is known
static void manyClients(unsigned seed, int clients, bool async){
  CTree<int> T(16, 12);
  std::vector<std::set<int> > sets(clients);
  std::vector<std::thread> threads;
  for(int c=0;c<clients;c++)
    threads.push_back(std::thread([&, c]{
      std::mt19937 rng(seed*100 + c);
      for(int i=0;i<3000;i++){
        int k = (rng()%200)*clients + c;
        int op = rng()%3;
        if(op == 0){
          bool e = sets[c].insert(k).second;
          if(async) T.insertAsync(k); else CHECK(T.insert(k) == e);
        } else if(op == 1){
          if(async) T.searchAsync(k); else CHECK(T.search(k) == (sets[c].count(k) > 0));
        } else {
          bool e = sets[c].erase(k) > 0;
          if(async) T.destroyAsync(k); else CHECK(T.destroy(k) == e);
        }
      }
    }));
  for(size_t i=0;i<threads.size();i++) threads[i].join();
  std::set<int> all;
  for(int c=0;c<clients;c++) all.insert(sets[c].begin(), sets[c].end());
  if(async) T.wait();
  for(int k=0;k<200*clients;k++) CHECK(T.search(k) == (all.count(k) > 0));
  CHECK(finish(T, all) > 1);
}

int main(){
  {//the cases that broke the 2012 version
    CTree<int> T(3, 8);
    T.insert(2); T.insert(1); T.insert(3);
    CHECK(T.search(1) && T.search(2) && T.search(3) && !T.search(4));
    CHECK(T.destroy(3) && T.insert(4) && T.search(4) && !T.search(3));
    CHECK(T.destroy(2) && T.search(1) && T.search(4)); //empties the middle partition
    std::set<int> S; S.insert(1); S.insert(4);
    CHECK(finish(T, S) == 3);
    bool threw = false;
    try { T.insert(5); } catch(const std::logic_error&){ threw = true; }
    CHECK(threw);
  }
  {//sorted input makes a list-shaped tree: must not overflow a stack or
   //create endless threads
    CTree<int> T(50, 8);
    std::set<int> S;
    for(int i=0;i<20000;i++){ T.insertAsync(i); S.insert(i); }
    T.wait();
    CHECK(T.search(19999));
    CHECK(finish(T, S) <= 8);
  }
  for(unsigned s=1;s<=20;s++){
    againstSet(s, 2 + s%7, 1 + s%16, 100, 3000);
    againstSet(s, 64, 8, 2000, 5000);
  }
  for(unsigned s=1;s<=10;s++){
    manyClients(s, 4, false);
    manyClients(s, 4, true);
  }
  puts("all tests passed");
  return 0;
}
