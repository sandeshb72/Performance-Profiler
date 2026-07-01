#include <stdio.h>
#include <stdlib.h>

static int fib(int n)
{
    if (n <= 1)
    {
        return n;
    }
    return fib(n - 1) + fib(n - 2);
}

static int checksum(int limit)
{
    int sum = 0;
    for (int i = 0; i < limit; ++i)
    {
        sum += (i * 17 + 3) % 11;
    }
    return sum;
}

static int mix_work(int n)
{
    int total = 0;
    for (int i = 1; i <= n; ++i)
    {
        total += checksum(i * 10);
    }
    return total;
}

int main(int argc, char **argv)
{
    int n = 8;
    if (argc > 1)
    {
        n = atoi(argv[1]);
    }

    const int f = fib(n);
    const int m = mix_work(n);
    printf("n=%d fib=%d mix=%d\n", n, f, m);
    return 0;
}

