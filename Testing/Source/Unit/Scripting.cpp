#define CATCH_CONFIG_RUNNER

#define WINDOWS_LEAN_AND_MEAN

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_session.hpp>

#include <Gorgon/Scripting/Embedding.h>
#include <Gorgon/Geometry/Point.h>
#include <Gorgon/Filesystem/Iterator.h>
#include <Gorgon/Filesystem.h>
#include <Gorgon/Geometry.h>


using namespace Gorgon::Scripting;
using namespace Gorgon;
using Gorgon::Geometry::Point;
using Gorgon::Geometry::LibGeometry;

int main (int argc, char * const argv[]) {
	VirtualMachine vm;
	vm.Activate();
	
	Gorgon::Geometry::InitializeScripting();
	
	vm.AddLibrary(Gorgon::Geometry::LibGeometry);	

	return Catch::Session().run( argc, argv );
}	


int checktestfn=0;

void TestFn(int a, int b=1) {
	checktestfn+=a*b;
}

void TestFn_1(int a) {
	TestFn(a);
}

class A {
public:
	A() { }
	explicit A(int bb) : bb(bb) { }
	explicit A(const std::string &) {}
	
	int a() {
		return 42;
	}
	
	int b(float a) {
		return int(42*a);
	}
	
	explicit operator std::string() const {
		return "A";
	}
	
	bool operator ==(const A &a) const {
		return bb==a.bb;
	}
	
	int bb;
};

std::ostream &operator <<(std::ostream &out, A a) {
	out<<a.bb;

	return out;
}


int bcount=0;

class B {
public:
	B() { bcount++; }
	explicit B(int bb) : bb(bb) { 
		bcount++;
	}

	~B() { bcount--; }
	
	int a() {
		return 42;
	}
	
	int b(float a) {
		return int(42*a);
	}
	
	explicit operator std::string() const {
		return String::From(bb);
	}
	
	int bb;
};

std::ostream &operator <<(std::ostream &out, B a) {
	out<<a.bb;

	return out;
}

TEST_CASE("Scripts", "[scripting]") {
	std::string scriptdir="../Source/Unit/Scripts";
	if(!Gorgon::Filesystem::IsDirectory(scriptdir)) {
		scriptdir="../Testing/Source/Unit/Scripts";
	}
	Gorgon::Filesystem::Iterator dir(scriptdir);

	auto console = Gorgon::Utils::StdConsole();
		
	for( ; dir.IsValid(); dir.Next()) {
		if(dir.Current().front() == '.') continue;
		std::ifstream file(scriptdir+"/"+dir.Current());
		console.SetBold();
		console.SetColor(Gorgon::Utils::Console::Yellow);
		std::cout<<"File: "<<dir.Current()<<std::endl;
		console.Reset();
		std::string line;
		bool outputmode=false;
		std::string code;
		std::string output;
		while( std::getline(file, line) ) {
			if(outputmode) {
				output+=line+"\n";
			}
			else if(Gorgon::String::Trim(line)=="## OUTPUT ##") {
				outputmode=true;
			}
			else {
				code+=line+"\n";
			}
		}
		
		if(output!="") output=output.substr(0, output.length()-1);
		
		std::stringstream codestream(code), outputstream(output), scriptoutput;
		Gorgon::Scripting::StreamInput input(codestream, Gorgon::Scripting::InputProvider::Programming, dir.Current());
		Gorgon::Scripting::VirtualMachine &vm=Gorgon::Scripting::VirtualMachine::Get();
		
		vm.SetOutput(scriptoutput);
		vm.Begin(input);
		try {
			vm.Run();
		}
		catch(const Exception &ex) {
			console.SetBold();
			console.SetColor(Gorgon::Utils::Console::Yellow);
			std::cout<<"ERROR: "<<dir.Current()<<std::endl;
			console.Reset();
			
			console.SetBold();
			std::cout<<"At line "<<ex.GetLine();
			console.SetBold(false);
			console.SetColor(Gorgon::Utils::Console::Red);
			std::cout<<": "<<ex.GetType();
			console.SetColor(Gorgon::Utils::Console::Default);
			std::cout<<": "<<ex.GetMessage()<<std::endl;
			if(ex.GetDetails()!="") {
				std::cout<<" > "<<ex.GetDetails()<<std::endl;
			}
			throw;
		}
		
		std::string line2;
		while(std::getline(outputstream, line),std::getline(scriptoutput, line2)) {
			REQUIRE(line==line2);
		}
		
		REQUIRE(outputstream.rdstate()==scriptoutput.rdstate());
	}
}

TEST_CASE("Basic scripting", "[firsttest]") {
	auto &vm=VirtualMachine::Get();
	
	auto myvaluetype = new MappedValueType<A>("myvaluetype", "test type");

	const Parameter param1("name", "heeelp", Types::Int());

	REQUIRE(param1.GetName() == "name");
	REQUIRE(param1.GetHelp() == "heeelp");
	REQUIRE(&param1.GetType() == Types::Int());

	const Parameter param2("name2", "heeelp", Types::Int(), OptionalTag);

	REQUIRE_FALSE(param2.IsReference());
	REQUIRE(param2.IsOptional());

	const Parameter param3(
		"name2", "heeelp", Types::Int(),
		Data(Types::Int(), 1),
		{Data(Types::Int(), 1), Data(Types::Int(), 2), Data(Types::Int(), 3)},
		OptionalTag
	);

	REQUIRE_FALSE(param3.IsReference());
	REQUIRE(param3.IsOptional());

	const Parameter param4(
		"name2", "heeelp", Types::Int(),
		Data::Invalid(),
		Gorgon::Scripting::OptionList(),
		OptionalTag
	);

	REQUIRE_FALSE(param4.IsReference());
	REQUIRE(param4.IsOptional());

	myvaluetype->AddConstructors({
		MapFunction(
			[](int value) { 
				return A(value); 
			}, myvaluetype, 
			{
				Parameter("value", "help", Types::Int())
			}
		)
	});

	Data d=myvaluetype->Construct({{Types::Int(), 14}});
	REQUIRE(d.GetValue<A>().bb==14);
	
}

TEST_CASE("Reference counting", "[Data]") {
	auto BType = new MappedReferenceType<B>("B", "B type");
	BType->MapConstructor<>({});
		
	BType->MapConstructor<int>({
		Parameter( "bb", "bb parameter",
			Types::Int()
		)
	});
	
	Data data=BType->Construct({});
	REQUIRE(bcount == 1);
	data=Data::Invalid();
	REQUIRE(bcount == 0);
	
	data=BType->Construct({{Types::Int(), 5}});
	{
		Data data2=data;
		REQUIRE(bcount == 1);
		data=Data::Invalid();
		REQUIRE(bcount == 1);
		data=BType->Construct({});
		REQUIRE(bcount == 2);
	}
	REQUIRE(bcount == 1);
	data=Data::Invalid();
	REQUIRE(bcount == 0);
}
