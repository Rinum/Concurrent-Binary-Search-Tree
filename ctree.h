#ifndef CTREE_H
#define CTREE_H

#include "tree.h"

//A binary search tree split into partitions, each owned by one thread.
//Any number of threads may call the operations at the same time, but none may
//still be running when stop() or the destructor is called.
template <class Object>
class CTree {
public:
  //a partition splits when it reaches maxNodes, until there are maxPartitions
  CTree(size_t maxNodes, int maxPartitions);
  ~CTree();

  //wait for the answer
  bool search(const Object& data);
  bool insert(const Object& data);  //false if it was already there
  bool destroy(const Object& data); //false if it was not there

  //send the command and return at once
  void searchAsync(const Object& data);
  void insertAsync(const Object& data);
  void destroyAsync(const Object& data);

  //returns when everything sent before this call has been carried out
  void wait();

  //finishes everything already sent, then ends all threads. Operations
  //after this throw
  void stop();

  //the tree of partitions; only safe to look at after stop()
  const Tree<Object>* partitions() const { return pRoot; }

private:
  CTree(const CTree&);
  CTree& operator=(const CTree&);

  void send(CommandType cmd, const Object& data, Result* result);
  bool ask(CommandType cmd, const Object& data);

  std::atomic<int> spare;
  Tree<Object>* pRoot;
  bool stopped;
};

#endif
