#include <iostream>
#include <fstream>
#include <Gorgon/Scripting/Compilers.h>
#include <Gorgon/Utils/Console.h>
#include <Gorgon/Scripting.h>

using namespace Gorgon;
using namespace Gorgon::Scripting;
using namespace Gorgon::Scripting::Compilers;


int main() {

	Programming parser;
	Initialize();
	auto console = Gorgon::Utils::StdConsole();
	

	//std::ofstream file("test.cpp");

	std::string str;
	
	std::size_t ind=0;
	
	while(true) {
		try {
			console.SetColor(console.White);
			console.SetBold(false);
			std::getline(std::cin, str);
			std::cout<<std::endl;
			
			if(str=="!q") {
				parser.Finalize();
				exit(0);
			}

			parser.Compile(str, 1);
			for(; ind<parser.List.size(); ind++)  {
				std::cout<<Disassemble(&parser.List[ind])<<std::endl;
			}

			//testlexer(str, &file);

			console.SetColor(console.Black);
			console.SetBold();
			std::cout << std::endl << std::endl << "---------------------------------" << std::endl;
		}
// 		catch(const ParseError &e) {
// 			console.SetColor(console.Red);
// 
// 			std::cout << e.What << std::endl;
// 
// 			//file << "REQUIRE_THROWS( parser.parse(\""<<str<<"\") );"<< std::endl;
// 		}
		catch(const char *e) {
			console.SetColor(console.Red);

			std::cout << e << std::endl;

			//file << "REQUIRE_THROWS( parser.parse(\""<<str<<"\") );"<< std::endl;
		}
	}
	

	return 0;
}
