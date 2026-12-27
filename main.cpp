//Benchmark: the partitioned tree against the same BST behind one lock.
//
//usage: run <nodes> [compare cost]
//
//Each tree is loaded with <nodes> even keys in balanced order. The clients then
//insert, search and destroy (a third each) random keys from a range twice that
//size, which keeps the number of nodes about constant. A run is timed until
//every operation has been carried out. [compare cost] makes each key
//comparison spin that many times, to stand in for expensive keys.
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>

#include "ctree.cpp"
#include "locked_tree.h"

static int compareCost = 0;

struct Key {
  int k;
  Key(int k = 0): k(k){}
};

inline bool operator<(const Key& a, const Key& b){
  for(int i=0;i<compareCost;i++)
    std::atomic_signal_fence(std::memory_order_seq_cst); //not optimized away
  return a.k < b.k;
}

typedef std::chrono::steady_clock Clock;

static double secondsSince(Clock::time_point start){
  return std::chrono::duration<double>(Clock::now() - start).count();
}

struct Random {
  uint64_t x;
  Random(uint64_t seed): x(seed*0x9E3779B97F4A7C15ull | 1){}
  uint32_t next(){
    x ^= x << 13; x ^= x >> 7; x ^= x << 17;
    return (uint32_t)(x >> 32);
  }
};

enum Mode { UNLOCKED, LOCKED, WAITING, SENDING };

struct Config {
  std::string name;
  Mode mode;
  int clients;
  Tree<Key>* plain;
  LockedTree<Key>* locked;
  CTree<Key>* split;
  long ops;                 //per client
  std::vector<double> rate; //operations per second, one per repeat
};

static void client(Config& c, uint64_t seed, int range, long& found){
  Random rng(seed);
  long hits = 0;
  for(long i=0;i<c.ops;i++){
    Key k(rng.next()%range);
    int op = rng.next()%3;
    switch(c.mode){
    case UNLOCKED:
      hits += op==0 ? c.plain->insertBST(k) : op==1 ? c.plain->searchBST(k) : c.plain->destroyBST(k);
      break;
    case LOCKED:
      hits += op==0 ? c.locked->insert(k) : op==1 ? c.locked->search(k) : c.locked->destroy(k);
      break;
    case WAITING:
      hits += op==0 ? c.split->insert(k) : op==1 ? c.split->search(k) : c.split->destroy(k);
      break;
    case SENDING:
      if(op==0) c.split->insertAsync(k); else if(op==1) c.split->searchAsync(k); else c.split->destroyAsync(k);
    }
  }
  found = hits;
}

static double timeRun(Config& c, uint64_t seed, int range){
  std::atomic<bool> go(false);
  std::vector<std::thread> threads;
  std::vector<long> found(c.clients);
  for(int i=0;i<c.clients;i++)
    threads.push_back(std::thread([&, i]{
      while(!go) std::this_thread::yield();
      client(c, seed*64 + i, range, found[i]);
    }));
  Clock::time_point start = Clock::now();
  go = true;
  for(size_t i=0;i<threads.size();i++) threads[i].join();
  if(c.split) c.split->wait();
  return secondsSince(start);
}

//even keys 0,2,..  middle first, so that the tree starts out balanced
template <class Insert>
static void load(int nodes, Insert insert){
  std::vector<std::pair<int,int> > todo(1, std::make_pair(0, nodes));
  for(size_t i=0;i<todo.size();i++){
    int lo = todo[i].first, hi = todo[i].second, mid = lo + (hi-lo)/2;
    insert(Key(2*mid));
    if(lo < mid) todo.push_back(std::make_pair(lo, mid));
    if(mid+1 < hi) todo.push_back(std::make_pair(mid+1, hi));
  }
}

static void sizes(const Tree<Key>* t, std::vector<size_t>& out){
  if(!t) return;
  sizes(t->pL, out);
  out.push_back(t->nodes);
  sizes(t->pR, out);
}

int main(int argc, char* argv[]){
  if(argc < 2){
    fprintf(stderr, "usage: %s <nodes> [compare cost]\n", argv[0]);
    return 1;
  }
  const int nodes = atoi(argv[1]);
  compareCost = argc > 2 ? atoi(argv[2]) : 0;
  if(nodes < 64 || nodes > 100000000){
    fprintf(stderr, "nodes must be from 64 to 100000000\n");
    return 1;
  }
  const int range = 2*nodes, repeats = 5;
  const double target = 0.12; //seconds per timed run
  const int clients[] = {1, 2, 4}, partitions[] = {1, 4, 8};

  std::atomic<int> spare(0);
  Tree<Key> plain(0, &spare);
  LockedTree<Key> locked;
  std::vector<std::unique_ptr<CTree<Key> > > split;
  load(nodes, [&](Key k){ plain.insertBST(k); });
  load(nodes, [&](Key k){ locked.insert(k); });
  for(int p : partitions){
    split.push_back(std::unique_ptr<CTree<Key> >(new CTree<Key>(std::max(2, nodes/p), p)));
    load(nodes, [&](Key k){ split.back()->insertAsync(k); });
    split.back()->wait();
  }

  std::vector<Config> configs;
  configs.push_back(Config{"no lock, one thread", UNLOCKED, 1, &plain, NULL, NULL, 0, {}});
  for(int c : clients)
    configs.push_back(Config{"single lock", LOCKED, c, NULL, &locked, NULL, 0, {}});
  for(int c : clients)
    configs.push_back(Config{"8 partitions, waiting", WAITING, c, NULL, NULL, split[2].get(), 0, {}});
  for(int p=0;p<3;p++)
    for(int c : clients)
      configs.push_back(Config{std::to_string(partitions[p]) + " partition" + (p?"s":"") + ", sending",
                               SENDING, c, NULL, NULL, split[p].get(), 0, {}});

  //find how many operations take about the target time
  uint64_t seed = 1;
  for(Config& c : configs){
    c.ops = 200;
    double s;
    while((s = timeRun(c, seed++, range)) < target/4)
      c.ops *= 2;
    c.ops = std::max(1L, (long)(c.ops*target/s));
  }
  //interleaved and in a new order each time, so that a slow moment on the
  //machine does not land on one configuration
  Random rng(12345);
  std::vector<size_t> order(configs.size());
  for(size_t i=0;i<order.size();i++) order[i] = i;
  for(int r=0;r<repeats;r++){
    for(size_t i=order.size()-1;i>0;i--) std::swap(order[i], order[rng.next()%(i+1)]);
    for(size_t i : order){
      Config& c = configs[i];
      c.rate.push_back(c.ops*c.clients/timeRun(c, seed++, range));
    }
  }

  printf("%d nodes, compare cost %d, %u hardware threads, median of %d (lowest - highest)\n",
         nodes, compareCost, std::thread::hardware_concurrency(), repeats);
  printf("%-24s %7s   %s\n", "", "clients", "thousand operations per second");
  for(Config& c : configs){
    std::sort(c.rate.begin(), c.rate.end());
    printf("%-24s %7d %9.0f   (%.0f - %.0f)\n", c.name.c_str(), c.clients,
           c.rate[repeats/2]/1e3, c.rate[0]/1e3, c.rate[repeats-1]/1e3);
  }
  for(size_t p=0;p<split.size();p++){
    split[p]->stop();
    std::vector<size_t> s;
    sizes(split[p]->partitions(), s);
    printf("nodes in each of %d:", (int)s.size());
    for(size_t n : s) printf(" %d", (int)n);
    printf("\n");
  }
  return 0;
}
