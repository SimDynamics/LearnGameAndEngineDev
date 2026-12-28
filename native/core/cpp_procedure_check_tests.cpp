#include "core/cpp_procedure_check.hpp"
#include <iostream>
#include <stdexcept>
using namespace lgaed::curriculum;

int main() {
    try {
        const CppProcedureCheck discount{"conditionalAssignment","precioFinal","total","","","12",{10},{"10"}};
        const CppProcedureCheck levels{"consecutiveCalls","main","nivel","siguiente","","",{4,5},{"3 4\n5"}};
        const CppProcedureCheck rounds{"copyThenCall","main","puntos","trasRonda","propuesta","4",{6,9},{"4 6\n9"}};
        const auto test=[](const CppProcedureCheck& c,std::string_view source,bool expected){
            const auto copy=cpp_procedure_instrument(source,c);
            if(copy.has_value()!=expected)throw std::runtime_error(std::string(source));
            if(copy) {
                const std::string needle="LGAED procedure step %lld\\n";
                std::size_t count=0,at=0;
                while((at=copy->find(needle,at))!=std::string::npos){++count;at+=needle.size();}
                if(count!=c.expected_steps.size()||!copy->starts_with("#include <cstdio>\n"))
                    throw std::runtime_error("Wrong instrumentation count");
            }
        };
        test(discount,R"(#include <iostream>
int precioFinal(int precio){int total{precio};if(precio>=10){total=precio-2;}return total;}
int main(){int precio{};std::cin>>precio;std::cout<<precioFinal(precio);})",true);
        test(discount,R"(int precioFinal(int p){int total=p;if(p>9) (total)-=2;return(total);})",true);
        test(discount,R"(int precioFinal(int p){int total=p;if(p>9){const int rebaja=2;total-=rebaja;}return total;})",true);
        test(discount,R"(int precioFinal(int p){if(p>=10)return p-2;return p;})",false);
        test(discount,R"(int precioFinal(int p){int total=p;if(p>=10){int total=p-2;}return total;})",false);
        test(discount,R"(int precioFinal(int p){int total=p;if(p>=10){/*total=p-2;*/}return total;})",false);
        test(discount,R"(int precioFinal(int p){int total=p;if(false){total=p-2;}return total;})",false);
        test(discount,R"(int precioFinal(int p){int total=p;return total;if(p>=10)total=p-2;})",false);
        test(discount,R"(int precioFinal(int p){int total=p;if(p>=10){total=p-2;}return p;})",false);
        test(levels,R"(int siguiente(int actual){return actual+1;}
int main(){int nivel{3};const int propuesta{siguiente(nivel)};std::cout<<nivel<<propuesta;
nivel=siguiente(nivel);nivel=siguiente(nivel);std::cout<<nivel;})",true);
        test(levels,R"(int main(){int nivel=3;cout<<nivel;(nivel)=(siguiente((nivel)));nivel=siguiente(nivel);cout<<nivel;})",true);
        test(levels,R"(int main(){int nivel=3;cout<<3<<4<<5;nivel=siguiente(nivel);nivel=siguiente(nivel);})",false);
        test(levels,R"(int main(){int nivel=3;nivel=siguiente(nivel);nivel=5;std::cout<<nivel;})",false);
        test(levels,R"(int main(){int nivel=3;nivel=siguiente(siguiente(nivel));std::cout<<nivel;})",false);
        test(levels,R"(int main(){int nivel=3;nivel=siguiente(nivel);nivel=siguiente(4);})",false);
        test(levels,R"(int main(){int nivel=3;{int nivel=3;nivel=siguiente(nivel);nivel=siguiente(nivel);}std::cout<<nivel;})",false);
        test(levels,R"(int main(){int nivel=3;return 0;nivel=siguiente(nivel);nivel=siguiente(nivel);})",false);
        test(rounds,R"(int main(){using namespace std;int puntos{};cin>>puntos;const int propuesta{trasRonda(puntos)};cout<<puntos<<propuesta;
puntos=propuesta;puntos=trasRonda(puntos);cout<<puntos;})",true);
        test(rounds,R"(int main(){int puntos=4;const int propuesta=trasRonda(puntos);cout<<puntos;
(puntos)=(propuesta);puntos=(trasRonda((puntos)));cout<<puntos;})",true);
        test(rounds,R"(int main(){int puntos=4;int propuesta=6;cout<<puntos;puntos=trasRonda(propuesta);cout<<puntos;})",false);
        test(rounds,R"(int main(){int puntos=4;int propuesta=6;cout<<puntos<<propuesta;puntos=propuesta;puntos=trasRonda(puntos);cout<<puntos;})",false);
        test(rounds,R"(int main(){int puntos=4;int propuesta=6;cout<<puntos;/* puntos=propuesta; */puntos=trasRonda(puntos);cout<<puntos;})",false);
        test(rounds,R"(int main(){int puntos=4;int propuesta=6;puntos=propuesta;puntos=trasRonda(puntos);cout<<puntos;})",false);
        test(rounds,R"(int main(){int puntos=4;int propuesta=6;cout<<puntos;puntos=propuesta;puntos=trasRonda(puntos);cout<<puntos;} // LGAED procedure step)",false);
        std::cout<<"cpp_procedure_check tests passed\n";
    } catch(const std::exception& e) {
        std::cerr<<e.what()<<'\n';return 1;
    }
}
