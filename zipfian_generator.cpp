// ZipfianGenerator.cpp - Zipfian-distributed key generator for benchmarking
#include <cmath>
#include <random>
#include <stdexcept>

class ZipfianGenerator {
private:
    int64_t items;
    double theta;
    double zetan;
    double zeta2theta;
    double alpha;
    double eta;
    std::mt19937_64 random;
    std::uniform_real_distribution<double> dist;
    
    static double zeta(int64_t n, double theta) {
        double sum = 0.0;
        for (int64_t i = 1; i <= n; i++) {
            sum += 1.0 / std::pow(static_cast<double>(i), theta);
        }
        return sum;
    }
    
public:
    ZipfianGenerator(int64_t items_, double theta_, uint64_t seed)
        : items(items_), theta(theta_), random(seed), dist(0.0, 1.0) {
        if (items < 2) {
            throw std::invalid_argument("items must be >= 2");
        }
        zetan = zeta(items, theta);
        zeta2theta = zeta(2, theta);
        alpha = 1.0 / (1.0 - theta);
        eta = (1.0 - std::pow(2.0 / items, 1.0 - theta)) / (1.0 - zeta2theta / zetan);
    }
    
    int64_t next() {
        double u = dist(random);
        double uz = u * zetan;
        if (uz < 1.0) {
            return 0;
        }
        if (uz < 1.0 + std::pow(0.5, theta)) {
            return 1;
        }
        return static_cast<int64_t>(items * std::pow(eta * u - eta + 1.0, alpha));
    }
};
