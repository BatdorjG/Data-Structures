#include "queue.hpp"
#include <string>

int main() {
    Queue<int> nums;
    int x = 10;
    nums.push(x);       // lvalue
    nums.push(20);      // rvalue
    nums.push(30);      // rvalue
    nums.print();       // 10 20 30

    nums.pop();
    nums.print();       // 20 30

    Queue<std::string> words;
    std::string s = "alpha";
    words.push(s);              // lvalue (copied)
    words.push("beta");         // rvalue (moved)
    words.print();              // alpha beta

    words.pop();
    words.print();              // beta
}
