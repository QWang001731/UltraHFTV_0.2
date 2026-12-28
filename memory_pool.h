#pragma once
#include<cstddef>
#include<memory>
#include<iostream>
using namespace std;

template<typename Tp>
struct MemPoolNode
{
    MemPoolNode()
    {
        next=nullptr;
        data=nullptr;
    }

    MemPoolNode*next;
    Tp*data;
};

template<typename Tp, size_t N>
class Memory_pool
{
    public:
    MemPoolNode<Tp>* MemPoolNodes;
    Tp* Tps;
    MemPoolNode<Tp>* head;
    MemPoolNode<Tp>* next;
    Memory_pool()
    {
        MemPoolNodes = new MemPoolNode<Tp>[N];
        Tps = new Tp[N];
        next = nullptr;

        for(int i=N-1;i>=0;i--)
        {
            MemPoolNodes[i].data = &Tps[i];
            MemPoolNodes[i].next = next;
            next = &MemPoolNodes[i];
        }

        head = &MemPoolNodes[0];
    }

    ~Memory_pool()
    {
        delete [] MemPoolNodes;
        delete [] Tps;
    }

    template<typename ...Args>
    MemPoolNode<Tp>* allocate(Args... args)
    {
        if(head != nullptr)
        {
            MemPoolNode<Tp>*ret = head;
            construct_at(head->data, forward<Args>(args)...);
            head=head->next;
            return ret;
        }

        cerr<<"memory pool exhausted\n";
        return nullptr;
    }

    void deallocate(MemPoolNode<Tp>*MemPoolNode)
    {
        destroy_at(MemPoolNode->data);

        MemPoolNode->next = head;
        head = MemPoolNode;
        
        return;
    }
    
};