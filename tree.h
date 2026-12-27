#ifndef TREE_H
#define TREE_H

#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

template <class Object>
struct Node {
  Node(const Object& d): data(d), pL(NULL), pR(NULL){}

  Object data;
  Node<Object>* pL;
  Node<Object>* pR;
};

//lets a caller wait for the answer to one command
class Result {
private:
  std::mutex the_mutex;
  std::condition_variable the_condition_variable;
  bool ready;
  bool value;
public:
  Result(): ready(false), value(false){}

  void set(bool v){
    //notify while holding the lock: the waiter may destroy this object
    //as soon as it can see that ready is true
    std::lock_guard<std::mutex> lock(the_mutex);
    value = v;
    ready = true;
    the_condition_variable.notify_one();
  }

  bool get(){
    std::unique_lock<std::mutex> lock(the_mutex);
    while(!ready)
      the_condition_variable.wait(lock);
    return value;
  }
};

//travels down the partitions behind all earlier commands; done when
//every partition has seen it
struct Barrier {
  Barrier(): outstanding(1){}
  std::atomic<int> outstanding;
  Result done;
};

enum CommandType { SEARCH, INSERT, DESTROY, BARRIER, STOP };

template <class Object>
struct Command {
  CommandType cmd;
  Object data;
  Result* result;   //NULL if nobody is waiting for the answer
  Barrier* barrier; //only for BARRIER
};

template <class Object>
class concurrent_queue {
private:
  std::queue<Object> the_queue;
  std::mutex the_mutex;
  std::condition_variable the_condition_variable;
public:
  void push(const Object& object){
    std::unique_lock<std::mutex> lock(the_mutex);
    the_queue.push(object);
    lock.unlock();
    the_condition_variable.notify_one();
  }

  void wait_and_pop(Object& popped_value){
    std::unique_lock<std::mutex> lock(the_mutex);
    while(the_queue.empty())
      the_condition_variable.wait(lock);

    popped_value = the_queue.front();
    the_queue.pop();
  }
};

//One partition. After start(), only its own thread touches its fields; other
//threads talk to it through Q.
template <class Object>
class Tree {
public:
  Tree(size_t maxNodes, std::atomic<int>* spare);
  ~Tree();

  //normal BST functions. The tree is a set: a duplicate insert returns false
  bool searchBST(const Object& data) const;
  bool insertBST(const Object& data);
  bool destroyBST(const Object& data);

  //subtree (partition) manager
  void start();
  void join();
  void run();

  concurrent_queue<Command<Object> > Q;

  Tree<Object>* pL;
  Tree<Object>* pR;
  Node<Object>* pRoot;
  size_t nodes;

private:
  Tree(const Tree&);
  Tree& operator=(const Tree&);

  Tree<Object>* route(const Object& data) const;
  void split();
  static size_t numOfNodes(const Node<Object>* node);

  size_t maxNodes;
  std::atomic<int>* spare; //partitions that may still be created

  //Fixed when a neighbor is created, so that deleting nodes can never
  //change where a key belongs. Empty until pL / pR is set.
  std::vector<Object> leftMax;  //keys <= leftMax[0] belong to pL
  std::vector<Object> rightMin; //keys >= rightMin[0] belong to pR

  std::thread worker;
};

#endif
