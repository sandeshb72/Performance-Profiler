#include <cstdlib>
#include <iostream>
#include <numeric>
#include <vector>

static long long weighted_sum(const std::vector<int> &values)
{
    long long total = 0;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        total += static_cast<long long>(i + 1) * values[i];
    }
    return total;
}

static std::vector<int> make_values(int n)
{
    std::vector<int> values;
    values.reserve(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i)
    {
        values.push_back((i * i + 7) % 19);
    }
    return values;
}

static int branchy_count(const std::vector<int> &values)
{
    int count = 0;
    for (int value : values)
    {
        if (value % 2 == 0)
        {
            count += value / 2;
        }
        else
        {
            count += value * 3 + 1;
        }
    }
    return count;
}

int main(int argc, char **argv)
{
    int n = 20;
    if (argc > 1)
    {
        n = std::atoi(argv[1]);
    }

    const std::vector<int> values = make_values(n);
    std::cout << "n=" << n
              << " weighted=" << weighted_sum(values)
              << " branchy=" << branchy_count(values)
              << " sum=" << std::accumulate(values.begin(), values.end(), 0)
              << '\n';
    return 0;
}

