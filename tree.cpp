#ifndef TREE_CPP
#define TREE_CPP

#include "tree.h"

template <class Object>
Tree<Object>::Tree(size_t maxNodes, std::atomic<int>* spare)
  : pL(NULL), pR(NULL), pRoot(NULL), nodes(0), maxNodes(maxNodes), spare(spare){}

template <class Object>
Tree<Object>::~Tree(){
  join();

  std::vector<Node<Object>*> todo;
  if(pRoot)
    todo.push_back(pRoot);
  while(!todo.empty()){
    Node<Object>* node = todo.back();
    todo.pop_back();
    if(node->pL) todo.push_back(node->pL);
    if(node->pR) todo.push_back(node->pR);
    delete node;
  }

  delete pL;
  delete pR;
}

template <class Object>
bool Tree<Object>::searchBST(const Object& data) const {
  const Node<Object>* pCur = pRoot;

  while(pCur != NULL){
    if(data < pCur->data)
      pCur = pCur->pL;
    else if(pCur->data < data)
      pCur = pCur->pR;
    else
      return true;
  }
  return false;
}

template <class Object>
bool Tree<Object>::insertBST(const Object& data){
  Node<Object>** link = &pRoot;

  while(*link != NULL){
    if(data < (*link)->data)
      link = &(*link)->pL;
    else if((*link)->data < data)
      link = &(*link)->pR;
    else
      return false;//already here
  }

  *link = new Node<Object>(data);
  nodes++;
  return true;
}

template <class Object>
bool Tree<Object>::destroyBST(const Object& data){
  Node<Object>** link = &pRoot;

  while(*link != NULL){
    if(data < (*link)->data)
      link = &(*link)->pL;
    else if((*link)->data < data)
      link = &(*link)->pR;
    else
      break;
  }
  if(*link == NULL)
    return false;//data not found

  if((*link)->pL != NULL && (*link)->pR != NULL){//two children
    Node<Object>* target = *link;
    link = &target->pR;
    while((*link)->pL != NULL)
      link = &(*link)->pL;
    target->data = (*link)->data;
  }

  Node<Object>* oldNode = *link;
  *link = (oldNode->pL != NULL) ? oldNode->pL : oldNode->pR;
  delete oldNode;
  nodes--;
  return true;
}

template <class Object>
size_t Tree<Object>::numOfNodes(const Node<Object>* node){
  size_t count = 0;
  std::vector<const Node<Object>*> todo;
  if(node)
    todo.push_back(node);
  while(!todo.empty()){
    node = todo.back();
    todo.pop_back();
    count++;
    if(node->pL) todo.push_back(node->pL);
    if(node->pR) todo.push_back(node->pR);
  }
  return count;
}

//the neighbor that owns data, or NULL if this partition does
template <class Object>
Tree<Object>* Tree<Object>::route(const Object& data) const {
  if(pR != NULL && !(data < rightMin[0]))
    return pR;
  if(pL != NULL && !(leftMax[0] < data))
    return pL;
  return NULL;
}

//Too many nodes: the root's right child and everything to its right become a
//new partition, and the same on the left. This partition keeps the middle.
template <class Object>
void Tree<Object>::split(){
  if(pRoot->pR != NULL && spare->fetch_sub(1) > 0){
    Node<Object>* node = pRoot->pR;
    pRoot->pR = node->pL;
    node->pL = NULL;

    Tree<Object>* TR = new Tree<Object>(maxNodes, spare);
    TR->pRoot = node;
    TR->nodes = numOfNodes(node);
    TR->pR = pR;
    TR->rightMin = rightMin;
    rightMin.assign(1, node->data);
    pR = TR;
    nodes -= TR->nodes;
    TR->start();
  }

  if(pRoot->pL != NULL && spare->fetch_sub(1) > 0){
    Node<Object>* node = pRoot->pL;
    pRoot->pL = node->pR;
    node->pR = NULL;

    Tree<Object>* TL = new Tree<Object>(maxNodes, spare);
    TL->pRoot = node;
    TL->nodes = numOfNodes(node);
    TL->pL = pL;
    TL->leftMax = leftMax;
    leftMax.assign(1, node->data);
    pL = TL;
    nodes -= TL->nodes;
    TL->start();
  }
}

template <class Object>
void Tree<Object>::start(){
  worker = std::thread(&Tree<Object>::run, this);
}

template <class Object>
void Tree<Object>::join(){
  if(worker.joinable())
    worker.join();
  //our thread has ended, so pL and pR can no longer change
  if(pL) pL->join();
  if(pR) pR->join();
}

template <class Object>
void Tree<Object>::run(){
  Command<Object> command;

  while(true){
    Q.wait_and_pop(command);

    if(command.cmd == STOP){
      if(pR) pR->Q.push(command);
      if(pL) pL->Q.push(command);
      return;
    }

    if(command.cmd == BARRIER){
      Barrier* barrier = command.barrier;
      barrier->outstanding += (pL != NULL) + (pR != NULL);
      if(pR) pR->Q.push(command);
      if(pL) pL->Q.push(command);
      if(--barrier->outstanding == 0)
        barrier->done.set(true);
      continue;
    }

    Tree<Object>* owner = route(command.data);
    if(owner != NULL){
      owner->Q.push(command);
      continue;
    }

    bool answer = false;
    if(command.cmd == SEARCH)
      answer = searchBST(command.data);
    else if(command.cmd == INSERT)
      answer = insertBST(command.data);
    else if(command.cmd == DESTROY)
      answer = destroyBST(command.data);

    if(command.result)
      command.result->set(answer);

    if(command.cmd == INSERT && answer && nodes >= maxNodes && spare->load() > 0)
      split();
  }
}

#endif
