#include <iostream>

int square(int x) {
    int result = x * x;
    return result;
}

int compute(int x) {
    int y = x + 1;
    int result = square(y);
    return result + 2;
}

int main() {
    asm volatile("int3");
    int answer = compute(4);
    cout << "Answer: " << answer << endl;
    return 0;
}
