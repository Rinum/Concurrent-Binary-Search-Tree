#ifndef CTREE_CPP
#define CTREE_CPP

#include "ctree.h"
#include "tree.cpp"

#include <stdexcept>

template <class Object>
CTree<Object>::CTree(size_t maxNodes, int maxPartitions)
  : spare(maxPartitions - 1), pRoot(NULL), stopped(false){
  if(maxNodes < 2 || maxPartitions < 1)
    throw std::invalid_argument("CTree needs maxNodes >= 2 and maxPartitions >= 1");

  pRoot = new Tree<Object>(maxNodes, &spare);
  pRoot->start();
}

template <class Object>
CTree<Object>::~CTree(){
  stop();
  delete pRoot;
}

template <class Object>
void CTree<Object>::send(CommandType cmd, const Object& data, Result* result){
  if(stopped)
    throw std::logic_error("CTree used after stop()");
  Command<Object> command = {cmd, data, result, NULL};
  pRoot->Q.push(command);
}

template <class Object>
bool CTree<Object>::ask(CommandType cmd, const Object& data){
  Result result;
  send(cmd, data, &result);
  return result.get();
}

template <class Object>
bool CTree<Object>::search(const Object& data){ return ask(SEARCH, data); }

template <class Object>
bool CTree<Object>::insert(const Object& data){ return ask(INSERT, data); }

template <class Object>
bool CTree<Object>::destroy(const Object& data){ return ask(DESTROY, data); }

template <class Object>
void CTree<Object>::searchAsync(const Object& data){ send(SEARCH, data, NULL); }

template <class Object>
void CTree<Object>::insertAsync(const Object& data){ send(INSERT, data, NULL); }

template <class Object>
void CTree<Object>::destroyAsync(const Object& data){ send(DESTROY, data, NULL); }

template <class Object>
void CTree<Object>::wait(){
  if(stopped)
    return;
  Barrier barrier;
  Command<Object> command = {BARRIER, Object(), NULL, &barrier};
  pRoot->Q.push(command);
  barrier.done.get();
}

template <class Object>
void CTree<Object>::stop(){
  if(stopped)
    return;
  stopped = true;
  Command<Object> command = {STOP, Object(), NULL, NULL};
  pRoot->Q.push(command);
  pRoot->join();
}

#endif
