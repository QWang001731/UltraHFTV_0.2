#pragma once
#include<cstddef>
#include<memory>
#include<iostream>
using namespace std;

template<typename Tp>
struct Node
{
    Node()
    {
        next=nullptr;
        data=nullptr;
    }

    Node*next;
    Tp*data;
};

template<typename Tp, size_t N>
class Memory_pool
{
    public:
    Node<Tp>* nodes;
    Tp* Tps;
    Node<Tp>* head;
    Node<Tp>* next;
    Memory_pool()
    {
        nodes = new Node<Tp>[N];
        Tps = new Tp[N];
        next = nullptr;

        for(int i=N-1;i>=0;i--)
        {
            nodes[i].data = &Tps[i];
            nodes[i].next = next;
            next = &nodes[i];
        }

        head = &nodes[0];
    }

    ~Memory_pool()
    {
        delete [] nodes;
        delete [] Tps;
    }

    template<typename ...Args>
    Node<Tp>* allocate(Args... args)
    {
        if(head != nullptr)
        {
            Node<Tp>*ret = head;
            construct_at(head->data, forward<Args>(args)...);
            head=head->next;
            return ret;
        }

        cerr<<"memory pool exhausted\n";
        return nullptr;
    }

    void deallocate(Node<Tp>*node)
    {
        destroy_at(node->data);

        node->next = head;
        head = node;
        
        return;
    }
    
};