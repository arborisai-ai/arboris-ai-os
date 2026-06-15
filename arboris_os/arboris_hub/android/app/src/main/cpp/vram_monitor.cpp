#include <cstdio>
#include <cstdlib>
#include <memory>
#include <string>
#include <array>

extern "C" {
    long get_vram_usage_kb() {
        // Consultamos o meminfo do serviço gráfico
        // 'dumpsys meminfo' retorna um relatório detalhado; extraímos o valor de GPU
        const char* cmd = "dumpsys meminfo | grep 'GPU' | head -n 1";
        std::array<char, 128> buffer;
        std::string result;
        
        std::unique_ptr<FILE, decltype(&pclose)> pipe(popen(cmd, "r"), pclose);
        if (!pipe) return 0;
        
        if (fgets(buffer.data(), buffer.size(), pipe.get()) != nullptr) {
            // Aqui convertemos a string bruta para o valor numérico
            // O dumpsys costuma retornar KB ou bytes dependendo da versão do Android
            return atol(buffer.data()); 
        }
        return 0;
    }
}