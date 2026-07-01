#include <iostream>
using namespace std;

int sumSquares(int n) {
    int sum = 0;
    for (int i = 1; i <= n; i++) {
        sum += i * i;
    }
    return sum;
}

int factorial(int n) {
    int ans = 1;
    for (int i = 1; i <= n; i++) {
        ans *= i;
    }
    return ans;
}

int main() {
    cout << "sumSquares = " << sumSquares(100) << endl;
    cout << "factorial = " << factorial(6) << endl;
    return 0;
}
