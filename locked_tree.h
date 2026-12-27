#ifndef LOCKED_TREE_H
#define LOCKED_TREE_H

#include "tree.cpp"

//The comparison: the same BST code, unpartitioned, behind one mutex.
template <class Object>
class LockedTree {
public:
  LockedTree(): spare(0), tree(0, &spare){}

  bool search(const Object& data){
    std::lock_guard<std::mutex> lock(the_mutex);
    return tree.searchBST(data);
  }
  bool insert(const Object& data){
    std::lock_guard<std::mutex> lock(the_mutex);
    return tree.insertBST(data);
  }
  bool destroy(const Object& data){
    std::lock_guard<std::mutex> lock(the_mutex);
    return tree.destroyBST(data);
  }

private:
  std::atomic<int> spare;
  std::mutex the_mutex;
  Tree<Object> tree; //never started, so it has no thread and never splits
};

#endif
