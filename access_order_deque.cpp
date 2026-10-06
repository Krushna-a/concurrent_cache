// AccessOrderDeque.cpp - Intrusive doubly-linked deque for LRU ordering
#include <functional>

template<typename K, typename V>
class AccessOrderDeque {
private:
    Node<K, V>* first;
    Node<K, V>* last;
    
public:
    AccessOrderDeque() : first(nullptr), last(nullptr) {}
    
    bool isEmpty() const {
        return first == nullptr;
    }
    
    Node<K, V>* peekFirst() const {
        return first;
    }
    
    void linkLast(Node<K, V>* node) {
        node->prev = last;
        node->next = nullptr;
        if (last == nullptr) {
            first = node;
        } else {
            last->next = node;
        }
        last = node;
    }
    
    Node<K, V>* pollFirst() {
        Node<K, V>* node = first;
        if (node != nullptr) {
            unlink(node);
        }
        return node;
    }
    
    void unlink(Node<K, V>* node) {
        Node<K, V>* prev = node->prev;
        Node<K, V>* next = node->next;
        if (prev == nullptr) {
            first = next;
        } else {
            prev->next = next;
        }
        if (next == nullptr) {
            last = prev;
        } else {
            next->prev = prev;
        }
        node->prev = nullptr;
        node->next = nullptr;
    }
    
    void moveToBack(Node<K, V>* node) {
        if (node != last) {
            unlink(node);
            linkLast(node);
        }
    }
    
    void forEach(std::function<void(Node<K, V>*)> action) {
        for (Node<K, V>* n = first; n != nullptr; n = n->next) {
            action(n);
        }
    }
};
