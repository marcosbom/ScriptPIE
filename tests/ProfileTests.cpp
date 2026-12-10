#include "Core/ProjectSource.h"
#include "Platform.Windows/WindowsNative.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <thread>

namespace {
namespace fs=std::filesystem;
int checks=0;
void check(bool value,const char* detail){++checks;if(!value)throw std::runtime_error(detail);}
struct Temp {
    fs::path path;
    Temp(){
        auto parent=fs::temp_directory_path();
        const auto stamp=std::chrono::steady_clock::now().time_since_epoch().count();
        for(int i=0;i<100&&!path.has_filename();++i){
            auto candidate=parent/("scriptpie-profile-"+std::to_string(stamp)+"-"+std::to_string(i));
            if(fs::create_directory(candidate))path=candidate;
        }
        check(!path.empty(),"exclusive temporary directory");
    }
    ~Temp(){if(!path.empty()){std::error_code error;fs::remove_all(path,error);}}
};
std::string quoted(const fs::path& path){return "\""+path.u8string()+"\"";}
std::string contents(const fs::path& path){std::ifstream file(path,std::ios::binary);return std::string(std::istreambuf_iterator<char>(file),{});}
void writeFixture(const fs::path& path,const std::string& bytes){
    std::ofstream file(path,std::ios::binary);
    check(bool(file.write(bytes.data(),std::streamsize(bytes.size()))),"prepare fixture");
}
pie::Program compile(const std::string& source,const std::string& routines={},const std::string& initExtra={}){
    std::string mainBody=source;
    std::string optionHeader;
    if(mainBody.rfind("Option String Code ANSI\n",0)==0){
        optionHeader="Option String Code ANSI\n";
        mainBody.erase(0,optionHeader.size());
    }
    const auto plan=pie::prepareIncludes("#Library \"Profile.spx\"\n"+optionHeader+initExtra);
    const auto decls=pie::loadSpxLibraries(plan,SCRIPTPIE_LIBRARY_DIR);
    auto p=pie::compileSources(mainBody,routines,&plan.initialization,{},[](auto&,auto&){return false;},decls);
    p.nativeServices=pie::windowsNativeServices();
    return p;
}
void expectCompile(const std::string& source,const std::string& routines={}){
    try{compile(source,routines);}catch(const pie::Error&){++checks;return;}
    throw std::runtime_error("expected compile error: "+source);
}
void expectRuntime(const std::string& source,pie::ErrorCode expected){
    try{pie::Runtime runtime(compile(source));runtime.cycle({});}
    catch(const pie::Error& error){
        if(error.code!=expected)throw std::runtime_error("unexpected runtime error code ("+std::to_string(int(error.code))+" != "+std::to_string(int(expected))+"): "+error.what());
        ++checks;return;
    }
    throw std::runtime_error("expected runtime error: "+source);
}

void testDefaultsAndBadHandle(){
    pie::Runtime rt(compile(R"(
Dim P As New Profile
Dim PadraoOk As Boolean = Profile.File = "" And Profile.AutoSave And Not Profile.Dirty And Not Profile.Exists
Dim InstOk As Boolean = P.File = "" And P.AutoSave And Not P.Dirty And Not P.Exists
Dim Fechou As Boolean = P.Close() And Profile.Close()
Dim TipoNome As String = TypeName(P)
Dim TipoId As Long = VarType(P)
)"));
    rt.cycle({});
    const auto& v=rt.variables();
    check(pie::truth(v.at("padraook"))&&pie::truth(v.at("instok"))&&pie::truth(v.at("fechou")),"default Profile and New Profile start clean");
    check(pie::display(v.at("tiponome"))=="Profile"&&std::get<int64_t>(v.at("tipoid"))==9,"TypeName and VarType for Profile");

    for(const std::string& call:{
        std::string("Dim x As Boolean = Profile.Reload()"),
        std::string("Dim x As Boolean = Profile.Save()"),
        std::string("Dim x As String = Profile.GetString(\"S\", \"K\")"),
        std::string("Dim x As Long = Profile.GetLong(\"S\", \"K\")"),
        std::string("Dim x As Double = Profile.GetDouble(\"S\", \"K\")"),
        std::string("Dim x As Boolean = Profile.GetBoolean(\"S\", \"K\")"),
        std::string("Dim x As String = Profile.GetOrCreateString(\"S\", \"K\", \"v\")"),
        std::string("Dim x As Long = Profile.GetOrCreateLong(\"S\", \"K\", 1)"),
        std::string("Dim x As Double = Profile.GetOrCreateDouble(\"S\", \"K\", 1.5)"),
        std::string("Dim x As Boolean = Profile.GetOrCreateBoolean(\"S\", \"K\", True)"),
        std::string("Dim x As Boolean = Profile.SetString(\"S\", \"K\", \"v\")"),
        std::string("Dim x As Boolean = Profile.SetLong(\"S\", \"K\", 1)"),
        std::string("Dim x As Boolean = Profile.SetDouble(\"S\", \"K\", 1.5)"),
        std::string("Dim x As Boolean = Profile.SetBoolean(\"S\", \"K\", True)"),
        std::string("Dim x As Boolean = Profile.HasSection(\"S\")"),
        std::string("Dim x As Boolean = Profile.HasKey(\"S\", \"K\")"),
        std::string("Dim x() As String\nx = Profile.Sections()"),
        std::string("Dim x() As String\nx = Profile.Keys(\"S\")"),
        std::string("Dim x As Boolean = Profile.DeleteKey(\"S\", \"K\")"),
        std::string("Dim x As Boolean = Profile.DeleteSection(\"S\")")
    }){
        expectRuntime(call+"\n",pie::ErrorCode::BadHandle);
    }
    expectRuntime("Dim U As Profile\nDim s As String = U.File\n",pie::ErrorCode::Uninitialized);
    expectRuntime("Dim U As Profile\nU.AutoSave = False\n",pie::ErrorCode::Uninitialized);
    expectRuntime("Dim U As Profile\nDim ok As Boolean = U.Close()\n",pie::ErrorCode::Uninitialized);
}

void testAutoSaveTypedAndCp1252(const fs::path& dir){
    const auto ini=dir/fs::u8path(u8"perfil ação.ini");
    const auto p=quoted(ini);
    // Pure reads on nonexistent file must NOT create it.
    {
        pie::Runtime rt(compile(
            "Dim Cfg As New Profile\nCfg.File = "+p+"\n"+
            "Dim ExisteAntes As Boolean = Cfg.Exists\n"
            "Dim S1 As String = Cfg.GetString(\"Sec\", \"K\")\n"
            "Dim S2 As String = Cfg.GetString(\"Sec\", \"K\", \"padrao\")\n"
            "Dim L1 As Long = Cfg.GetLong(\"Sec\", \"L\")\n"
            "Dim L2 As Long = Cfg.GetLong(\"Sec\", \"L\", -77)\n"
            "Dim D1 As Double = Cfg.GetDouble(\"Sec\", \"D\")\n"
            "Dim D2 As Double = Cfg.GetDouble(\"Sec\", \"D\", 2.5)\n"
            "Dim B1 As Boolean = Cfg.GetBoolean(\"Sec\", \"B\")\n"
            "Dim B2 As Boolean = Cfg.GetBoolean(\"Sec\", \"B\", True)\n"
            "Dim TemSec As Boolean = Cfg.HasSection(\"Sec\")\n"
            "Dim TemKey As Boolean = Cfg.HasKey(\"Sec\", \"K\")\n"
            "Dim DelK As Boolean = Cfg.DeleteKey(\"Sec\", \"K\")\n"
            "Dim DelS As Boolean = Cfg.DeleteSection(\"Sec\")\n"
            "Dim Rel As Boolean = Cfg.Reload()\n"
            "Dim NSec As Long = Cfg.Sections().Length\n"
            "Dim NKey As Long = Cfg.Keys(\"Sec\").Length\n"
            "Dim Sujo As Boolean = Cfg.Dirty\n"
            "Dim ExisteDepois As Boolean = Cfg.Exists\n"));
        rt.cycle({});
        const auto& v=rt.variables();
        check(!fs::exists(ini)&&!pie::truth(v.at("existeantes"))&&!pie::truth(v.at("existedepois"))&&!pie::truth(v.at("sujo")),"pure reads do not create file or set Dirty");
        check(pie::display(v.at("s1")).empty()&&pie::display(v.at("s2"))=="padrao","GetString defaults");
        check(std::get<int64_t>(v.at("l1"))==0&&std::get<int64_t>(v.at("l2"))==-77,"GetLong defaults");
        check(std::get<double>(v.at("d1"))==0.0&&std::get<double>(v.at("d2"))==2.5,"GetDouble defaults");
        check(!pie::truth(v.at("b1"))&&pie::truth(v.at("b2")),"GetBoolean defaults");
        check(!pie::truth(v.at("temsec"))&&!pie::truth(v.at("temkey"))&&!pie::truth(v.at("delk"))&&!pie::truth(v.at("dels"))&&!pie::truth(v.at("rel")),"missing section/key queries");
        check(std::get<int64_t>(v.at("nsec"))==0&&std::get<int64_t>(v.at("nkey"))==0,"empty Sections and Keys");
    }

    // GetOrCreate with AutoSave=True creates exact CP1252 CRLF without BOM.
    {
        pie::Runtime rt(compile(
            "Dim Cfg As New Profile\nCfg.File = "+p+"\n"+
            std::string(u8"Dim Nome As String = Cfg.GetOrCreateString(\"Calibração\", \"Nome\", \"€ 10 ação\")\n")+
            u8"Dim Vazio As String = Cfg.GetOrCreateString(\"calibração\", \"Vazio\", \"\")\n"
            u8"Dim Minimo As Long = Cfg.GetOrCreateLong(\"CALIBRAÇÃO\", \"Minimo\", -9223372036854775808)\n"
            u8"Dim Maximo As Long = Cfg.GetOrCreateLong(\"Calibração\", \"Maximo\", 9223372036854775807)\n"
            u8"Dim Ganho As Double = Cfg.GetOrCreateDouble(\"Calibração\", \"Ganho\", 1.25)\n"
            u8"Dim ZeroNeg As Double = Cfg.GetOrCreateDouble(\"Calibração\", \"ZeroNeg\", -0.0)\n"
            u8"Dim Ativo As Boolean = Cfg.GetOrCreateBoolean(\"Calibração\", \"Ativo\", True)\n"
            u8"Dim Inativo As Boolean = Cfg.GetOrCreateBoolean(\"Calibração\", \"Inativo\", False)\n"
            "Dim Existe As Boolean = Cfg.Exists\n"
            "Dim Sujo As Boolean = Cfg.Dirty\n"
            "Dim PrimeiraLetra As String = Cfg.File(1)\n"));
        rt.cycle({});
        const auto& v=rt.variables();
        check(pie::truth(v.at("existe"))&&!pie::truth(v.at("sujo")),"AutoSave creates file and clears Dirty");
        check(pie::display(v.at("nome"))==u8"€ 10 ação"&&pie::display(v.at("vazio")).empty(),"GetOrCreateString CP1252 and empty value");
        check(std::get<int64_t>(v.at("minimo"))==INT64_MIN&&std::get<int64_t>(v.at("maximo"))==INT64_MAX,"GetOrCreateLong 64-bit extremes");
        check(std::get<double>(v.at("ganho"))==1.25&&std::get<double>(v.at("zeroneg"))==0.0,"GetOrCreateDouble values");
        check(pie::truth(v.at("ativo"))&&!pie::truth(v.at("inativo")),"GetOrCreateBoolean values");
        check(!pie::display(v.at("primeiraletra")).empty(),"string indexing on Profile.File works");

        const std::string expected=
            "[Calibra\xe7\xe3o]\r\n"
            "Nome=\x80 10 a\xe7\xe3o\r\n"
            "Vazio=\r\n"
            "Minimo=-9223372036854775808\r\n"
            "Maximo=9223372036854775807\r\n"
            "Ganho=1.25\r\n"
            "ZeroNeg=0\r\n"
            "Ativo=True\r\n"
            "Inativo=False\r\n";
        check(contents(ini)==expected,"exact CP1252 CRLF output with -0.0 normalized to 0");
    }

    // Re-reading existing values via GetOrCreate must NOT rewrite disk or overwrite empty value.
    const auto stamp=fs::last_write_time(ini);
    const auto before=contents(ini);
    {
        pie::Runtime rt(compile(
            "Dim Cfg As New Profile\nCfg.File = "+p+"\n"+
            std::string(u8"Dim Nome As String = Cfg.GetOrCreateString(\" CALIBRAÇÃO \", \" nome \", \"outro\")\n")+
            u8"Dim Vazio As String = Cfg.GetOrCreateString(\"calibração\", \"VAZIO\", \"nao_sobrescrever\")\n"
            u8"Dim Minimo As Long = Cfg.GetOrCreateLong(\"calibração\", \"minimo\", 0)\n"
            u8"Dim Ganho As Double = Cfg.GetOrCreateDouble(\"calibração\", \"ganho\", 9.9)\n"
            u8"Dim Ativo As Boolean = Cfg.GetOrCreateBoolean(\"calibração\", \"ativo\", False)\n"
            u8"Dim Inativo As Boolean = Cfg.GetOrCreateBoolean(\"calibração\", \"inativo\", True)\n"));
        rt.cycle({});
        const auto& v=rt.variables();
        check(pie::display(v.at("nome"))==u8"€ 10 ação"&&pie::display(v.at("vazio")).empty(),"existing non-empty and empty strings preserved");
        check(std::get<int64_t>(v.at("minimo"))==INT64_MIN&&std::get<double>(v.at("ganho"))==1.25&&pie::truth(v.at("ativo"))&&!pie::truth(v.at("inativo")),"existing typed values returned");
        check(fs::last_write_time(ini)==stamp&&contents(ini)==before,"GetOrCreate on existing keys does not rewrite disk");
    }

    // ANSI script encoding round-trip agrees with CP1252 bytes.
    {
        pie::Runtime rt(compile(
            "Option String Code ANSI\nDim Cfg As New Profile\nCfg.File = "+p+"\n"+
            std::string(u8"Dim Nome As String = Cfg.GetString(\"Calibração\", \"Nome\")\n")+
            u8"Cfg.SetString(\"Calibração\", \"Copiado\", Nome)\n"));
        rt.cycle({});
        check(contents(ini)==before+"Copiado=\x80 10 a\xe7\xe3o\r\n","ANSI script round-trips CP1252 bytes");
    }
}

void testBatchAutoSaveReloadClose(const fs::path& dir){
    const auto ini=dir/"batch.ini",second=dir/"second.ini";
    const auto p=quoted(ini),p2=quoted(second);
    writeFixture(second,"[Outro]\r\nValor=99\r\n");

    pie::Runtime rt(compile(
        "Dim Cfg As New Profile\n"
        "Cfg.AutoSave = False\n"
        "Cfg.File = "+p+"\n"
        "Cfg.SetString(\"A\", \"Texto\", \" 1 = 2 ; ok \")\n"
        "Cfg.SetLong(\"A\", \"Numero\", 42)\n"
        "Cfg.SetDouble(\"A\", \"Fator\", -3.5)\n"
        "Cfg.SetBoolean(\"A\", \"Flag\", True)\n"
        "Dim Sujo1 As Boolean = Cfg.Dirty\n"
        "Dim ExisteAntes As Boolean = Cfg.Exists\n"
        "Dim Gravou As Boolean = Cfg.Save()\n"
        "Dim Sujo2 As Boolean = Cfg.Dirty\n"
        "Dim ExisteDepois As Boolean = Cfg.Exists\n"
        "Cfg.SetLong(\"A\", \"Numero\", 999)\n"
        "Dim EmMemoria As Long = Cfg.GetLong(\"A\", \"Numero\")\n"
        "Dim Sujo3 As Boolean = Cfg.Dirty\n"
        "Dim Recarregou As Boolean = Cfg.Reload()\n"
        "Dim AposReload As Long = Cfg.GetLong(\"A\", \"Numero\")\n"
        "Dim Sujo4 As Boolean = Cfg.Dirty\n"
        "Dim Literal As String = Cfg.GetString(\"A\", \"Texto\")\n"
        "Cfg.File = "+p2+"\n"
        "Dim DoSegundo As Long = Cfg.GetLong(\"Outro\", \"Valor\")\n"
        "Cfg.Close()\n"
        "Dim AutoPreservado As Boolean = Not Cfg.AutoSave And Cfg.File = \"\" And Not Cfg.Dirty And Not Cfg.Exists\n"));
    rt.cycle({});
    const auto& v=rt.variables();
    check(pie::truth(v.at("sujo1"))&&!pie::truth(v.at("existeantes")),"AutoSave=False buffers in memory without writing disk");
    check(pie::truth(v.at("gravou"))&&!pie::truth(v.at("sujo2"))&&pie::truth(v.at("existedepois")),"Save persists atomically and clears Dirty");
    check(std::get<int64_t>(v.at("emmemoria"))==999&&pie::truth(v.at("sujo3")),"in-memory mutation visible before Reload");
    check(pie::truth(v.at("recarregou"))&&std::get<int64_t>(v.at("aposreload"))==42&&!pie::truth(v.at("sujo4")),"Reload discards unsaved edits");
    check(pie::display(v.at("literal"))==" 1 = 2 ; ok ","GetString preserves leading/trailing spaces, = and ;");
    check(std::get<int64_t>(v.at("dosegundo"))==99&&pie::truth(v.at("autopreservado")),"switching File and Close preserve AutoSave");
    check(contents(ini)=="[A]\r\nTexto= 1 = 2 ; ok \r\nNumero=42\r\nFator=-3.5\r\nFlag=True\r\n","exact batch saved file");

    // External modification picked up by Reload.
    {
        pie::Runtime r2(compile(
            "Dim P As New Profile\nP.File = "+p+"\n"
            "Dim Antes As Long = P.GetLong(\"A\", \"Numero\")\n"
            "Files.WriteText("+p+", \"[A]\" & vbCrLf & \"Numero=777\" & vbCrLf, \"ANSI\", True)\n"
            "Dim AindaCache As Long = P.GetLong(\"A\", \"Numero\")\n"
            "P.Reload()\n"
            "Dim Depois As Long = P.GetLong(\"A\", \"Numero\")\n"));
        r2.cycle({});
        const auto& w=r2.variables();
        check(std::get<int64_t>(w.at("antes"))==42&&std::get<int64_t>(w.at("aindacache"))==42&&std::get<int64_t>(w.at("depois"))==777,"Reload refreshes external disk edits");
    }
}

void testCommentsSectionsKeysAndDeletes(const fs::path& dir){
    const auto ini=dir/"structured.ini";
    // Mix LF and CRLF, comments, duplicate sections, duplicate keys, numeric/bool variants.
    writeFixture(ini,
        "; cabecalho\n"
        "# segundo comentario\n"
        "[Video]\n"
        "Largura =  +1920 \n"
        "Taxa = 59.94 \n"
        "VSync = 1\n"
        "HDR = 0\n"
        "largura=800\n"
        "\n"
        "[Audio]\r\n"
        "; comentario audio\r\n"
        "Volume=0.75\r\n"
        "Mudo=false\r\n"
        "\r\n"
        "[VIDEO]\n"
        "Extra=sim\n"
        "\n"
        "[Controle]\n"
        "Morto=0.15\n");

    pie::Runtime rt(compile(
        "Dim P As New Profile\nP.File = "+quoted(ini)+"\n"
        "Dim L As Long = P.GetLong(\"video\", \"largura\")\n"
        "Dim T As Double = P.GetDouble(\"Video\", \"Taxa\")\n"
        "Dim V As Boolean = P.GetBoolean(\"Video\", \"VSync\")\n"
        "Dim H As Boolean = P.GetBoolean(\"Video\", \"HDR\")\n"
        "Dim M As Boolean = P.GetBoolean(\"Audio\", \"Mudo\")\n"
        "Dim Secs() As String\n"
        "Secs = P.Sections()\n"
        "Dim VidKeys() As String\n"
        "VidKeys = P.Keys(\"video\")\n"
        "Dim ContagemFor As Long\n"
        "For Each s As String In P.Sections()\n"
        "    ContagemFor++\n"
        "Next s\n"
        "Dim PrimeiraSec As String = P.Sections()(0)\n"
        "Dim TotalSecs As Long = P.Sections().Length\n"
        "Dim ApagouDup As Boolean = P.DeleteKey(\"VIDEO\", \"Largura\")\n"
        "Dim AindaTemLarg As Boolean = P.HasKey(\"Video\", \"Largura\")\n"
        "Dim ApagouDup2 As Boolean = P.DeleteKey(\"Video\", \"Largura\")\n"
        "Dim ApagouAudio As Boolean = P.DeleteSection(\"audio\")\n"
        "Dim TemAudio As Boolean = P.HasSection(\"Audio\")\n"
        "Dim ApagouAudio2 As Boolean = P.DeleteSection(\"Audio\")\n"
        "P.SetString(\"Controle\", \"Novo\", \"ok\")\n"
        "Dim SecsDepois() As String\n"
        "SecsDepois = P.Sections()\n"));
    rt.cycle({});
    const auto& vars=rt.variables();
    const auto arrs=rt.arraySnapshots();
    check(std::get<int64_t>(vars.at("l"))==1920&&std::fabs(std::get<double>(vars.at("t"))-59.94)<1e-12,"trimmed +Long and Double parsing");
    check(pie::truth(vars.at("v"))&&!pie::truth(vars.at("h"))&&!pie::truth(vars.at("m")),"1/0/false Boolean parsing");
    check(std::get<int64_t>(vars.at("contagemfor"))==3&&std::get<int64_t>(vars.at("totalsecs"))==3&&pie::display(vars.at("primeirasec"))=="Video","Sections deduplicates [Video]/[VIDEO] and works with For Each, Length and indexing");
    const auto& secs=arrs.at("secs").elements;
    check(secs.size()==3&&pie::display(secs[0])=="Video"&&pie::display(secs[1])=="Audio"&&pie::display(secs[2])=="Controle","Sections order and original casing");
    const auto& vkeys=arrs.at("vidkeys").elements;
    check(vkeys.size()==5&&pie::display(vkeys[0])=="Largura"&&pie::display(vkeys[1])=="Taxa"&&pie::display(vkeys[2])=="VSync"&&pie::display(vkeys[3])=="HDR"&&pie::display(vkeys[4])=="Extra","Keys merges duplicate sections and deduplicates keys");
    check(pie::truth(vars.at("apagoudup"))&&!pie::truth(vars.at("aindatemlarg"))&&!pie::truth(vars.at("apagoudup2")),"DeleteKey removes all duplicate occurrences");
    check(pie::truth(vars.at("apagouaudio"))&&!pie::truth(vars.at("temaudio"))&&!pie::truth(vars.at("apagouaudio2")),"DeleteSection removes section cleanly");
    const auto& secsAfter=arrs.at("secsdepois").elements;
    check(secsAfter.size()==2&&pie::display(secsAfter[0])=="Video"&&pie::display(secsAfter[1])=="Controle","Sections after DeleteSection");

    const auto saved=contents(ini);
    check(saved.find("; cabecalho\r\n# segundo comentario\r\n")==0,"header comments preserved and normalized to CRLF");
    check(saved.find("[Audio]")==std::string::npos&&saved.find("Volume=")==std::string::npos,"deleted section gone from disk");
    check(saved.find("Largura")==std::string::npos&&saved.find("largura")==std::string::npos,"deleted duplicate keys gone from disk");
    check(saved.find("[Controle]\r\nMorto=0.15\r\nNovo=ok\r\n")!=std::string::npos,"new key inserted inside existing section");
}

void testInstancesRoutinesWatchAndWorkers(const fs::path& dir){
    const auto f1=dir/"inst1.ini",f2=dir/"inst2.ini",f3=dir/"worker.ini";
    const std::string routines=
        "Sub GravarVal(ByVal P As Profile, ByVal Chave As String, ByVal N As Long)\n"
        "    P.SetLong(\"Dados\", Chave, N)\n"
        "    Set P = New Profile\n"
        "End Sub\n"
        "Sub TrocarRef(ByRef P As Profile, ByVal Caminho As String)\n"
        "    Set P = New Profile\n"
        "    P.File = Caminho\n"
        "    P.SetString(\"Dados\", \"Origem\", \"trocado\")\n"
        "End Sub\n"
        "Function Abrir(ByVal Caminho As String) As Profile\n"
        "    Dim Novo As New Profile\n"
        "    Novo.File = Caminho\n"
        "    Return Novo\n"
        "End Function\n"
        "Function Contar(ByVal Itens() As String) As Long\n"
        "    Return Itens.Length\n"
        "End Function\n"
        "Function WorkerIni(ByVal Codigo As Long) As Long\n"
        "    Dim W As New Profile\n"
        "    W.File = "+quoted(f3)+"\n"
        "    W.SetLong(\"Worker\", \"Codigo\", Codigo)\n"
        "    Return W.GetLong(\"Worker\", \"Codigo\")\n"
        "End Function\n";

    pie::Runtime rt(compile(
        "If Not Iniciou Then\n"
        "    Iniciou = True\n"
        "    Profile.File = "+quoted(f1)+"\n"
        "    Profile.SetString(\"Global\", \"A\", \"1\")\n"
        "    Set P = Abrir("+quoted(f2)+")\n"
        "    GravarVal(P, \"X\", 10)\n"
        "    ValorX = P.GetLong(\"Dados\", \"X\")\n"
        "    TotalGlobal = Contar(Profile.Sections())\n"
        "    TrocarRef(P, "+quoted(f1)+")\n"
        "    Trocado = P.GetString(\"Dados\", \"Origem\")\n"
        "    P.AutoSave = False\n"
        "    P.SetString(\"Dados\", \"Pendente\", \"sim\")\n"
        "    Tarefa.Execute = AddressOf WorkerIni\n"
        "    Tarefa.Value = 55\n"
        "    Tarefa.Start\n"
        "End If\n"
        "If Not Feito And Tarefa.Status = \"Completed\" Then\n"
        "    ResWorker = Tarefa.LastReturn\n"
        "    Feito = True\n"
        "End If\n",routines,
        "Public Iniciou As Boolean\n"
        "Public Feito As Boolean\n"
        "Public P As Profile\n"
        "Public ValorX As Long\n"
        "Public TotalGlobal As Long\n"
        "Public Trocado As String\n"
        "Public Tarefa As New Thread\n"
        "Public ResWorker As Long\n"));
    rt.cycle({});
    for(int i=0;i<200&&!pie::truth(rt.variables().at("feito"));++i){
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        rt.cycle({});
    }
    const auto& v=rt.variables();
    check(pie::truth(v.at("feito")),"worker completed within 1 second");
    check(std::get<int64_t>(v.at("valorx"))==10&&std::get<int64_t>(v.at("totalglobal"))==1,"ByVal shares Profile instance and does not rebind caller; Sections passes to array param");
    check(pie::display(v.at("trocado"))=="trocado","ByRef rebinds Profile variable and Function returns Profile");
    check(std::get<int64_t>(v.at("resworker"))==55&&contents(f3)=="[Worker]\r\nCodigo=55\r\n","Profile works inside isolated BASIC worker");

    const auto inspected=rt.inspectedVariables();
    check(pie::display(inspected.at("profile.file"))==f1.u8string()&&pie::truth(inspected.at("profile.autosave"))&&!pie::truth(inspected.at("profile.dirty")),"Watch snapshot exposes default Profile properties");
    check(pie::display(inspected.at("p.file"))==f1.u8string()&&!pie::truth(inspected.at("p.autosave"))&&pie::truth(inspected.at("p.dirty")),"Watch snapshot exposes named Profile instance properties");
}

void testErrorsAtomicityAndLimits(const fs::path& dir){
    const auto good=dir/"good.ini",malformed=dir/"malformed.ini",bom8=dir/"bom8.ini",bom16=dir/"bom16.ini",nul=dir/"zerobyte.ini",big=dir/"big.ini";
    writeFixture(good,"[Ok]\r\nV=123\r\n");
    writeFixture(malformed,
        "[Bad]\r\n"
        "NotInt=abc\r\n"
        "FracInt=1.5\r\n"
        "HugeInt=99999999999999999999\r\n"
        "CommaDbl=1,5\r\n"
        "HugeDbl=1e999\r\n"
        "BadBool=yes\r\n"
        "EmptyVal=\r\n");
    writeFixture(bom8,"\xEF\xBB\xBF[S]\r\nK=1\r\n");
    writeFixture(bom16,std::string("\xFF\xFE[\0S\0]\0",8));
    writeFixture(nul,std::string("[S]\r\nK=a\0b\r\n",11));
    writeFixture(big,std::string(1024*1024+10,'A'));

    // Malformed typed values throw proper codes and GetOrCreate does NOT overwrite them.
    const auto badBefore=contents(malformed);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Long = P.GetLong(\"Bad\", \"NotInt\")\n",pie::ErrorCode::TypeMismatch);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Long = P.GetLong(\"Bad\", \"FracInt\")\n",pie::ErrorCode::TypeMismatch);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Long = P.GetLong(\"Bad\", \"EmptyVal\")\n",pie::ErrorCode::TypeMismatch);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Long = P.GetLong(\"Bad\", \"HugeInt\")\n",pie::ErrorCode::Overflow);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Long = P.GetOrCreateLong(\"Bad\", \"NotInt\", 7)\n",pie::ErrorCode::TypeMismatch);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Double = P.GetDouble(\"Bad\", \"CommaDbl\")\n",pie::ErrorCode::TypeMismatch);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Double = P.GetDouble(\"Bad\", \"HugeDbl\")\n",pie::ErrorCode::Overflow);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Double = P.GetOrCreateDouble(\"Bad\", \"CommaDbl\", 1.0)\n",pie::ErrorCode::TypeMismatch);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Boolean = P.GetBoolean(\"Bad\", \"BadBool\")\n",pie::ErrorCode::TypeMismatch);
    expectRuntime("Dim P As New Profile\nP.File = "+quoted(malformed)+"\nDim x As Boolean = P.GetOrCreateBoolean(\"Bad\", \"BadBool\", True)\n",pie::ErrorCode::TypeMismatch);
    check(contents(malformed)==badBefore,"failed typed reads/GetOrCreate never overwrite malformed file");

    // Encoding/BOM/NUL/Size/Path errors and atomic preservation of previous state.
    {
        pie::Runtime rt(compile(
            "Dim P As New Profile\nP.File = "+quoted(good)+"\n"
            "Dim E1 As Long\nDim E2 As Long\nDim E3 As Long\nDim E4 As Long\nDim E5 As Long\nDim E6 As Long\n"
            "On Error Resume Next\n"
            "P.File = "+quoted(bom8)+"\nE1 = Err.Number\n"
            "P.File = "+quoted(bom16)+"\nE2 = Err.Number\n"
            "P.File = "+quoted(nul)+"\nE3 = Err.Number\n"
            "P.File = "+quoted(big)+"\nE4 = Err.Number\n"
            "P.File = "+quoted(dir)+"\nE5 = Err.Number\n"
            "P.File = \"relativo.ini\"\nE6 = Err.Number\n"
            "Dim Preservado As Long = P.GetLong(\"Ok\", \"V\")\n"
            "Dim CaminhoMantido As String = P.File\n"));
        rt.cycle({});
        const auto& v=rt.variables();
        check(std::get<int64_t>(v.at("e1"))==1005&&std::get<int64_t>(v.at("e2"))==1005&&std::get<int64_t>(v.at("e3"))==1005,"BOM and NUL files rejected with 1005");
        check(std::get<int64_t>(v.at("e4"))==14&&std::get<int64_t>(v.at("e5"))==57&&std::get<int64_t>(v.at("e6"))==5,"size > 1 MiB, directory and relative path rejected");
        check(std::get<int64_t>(v.at("preservado"))==123&&pie::display(v.at("caminhomantido"))==good.u8string(),"failed File assignment preserves previous state atomically");
        expectRuntime("Dim P As New Profile\nP.File = "+quoted(dir/"nul.ini")+"\n",pie::ErrorCode::InvalidArgument);
    }

    // Atomic rollback on AutoSave disk failure (missing parent directory).
    {
        const auto missing=dir/"no-such-folder"/"p.ini";
        pie::Runtime rt(compile(
            "Dim P As New Profile\nP.File = "+quoted(missing)+"\n"
            "Dim Codigo As Long\nOn Error Resume Next\n"
            "P.SetString(\"S\", \"K\", \"V\")\nCodigo = Err.Number\n"
            "Dim TemChave As Boolean = P.HasKey(\"S\", \"K\")\n"
            "Dim Sujo As Boolean = P.Dirty\n"));
        rt.cycle({});
        const auto& v=rt.variables();
        check(std::get<int64_t>(v.at("codigo"))==57&&!pie::truth(v.at("temchave"))&&!pie::truth(v.at("sujo")),"AutoSave disk failure rolls back memory state cleanly");
    }

    // Invalid section, key, value, and non-CP1252 characters.
    const auto p=quoted(good);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"\", \"K\", \"V\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"a[b\", \"K\", \"V\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"S\", \"\", \"V\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"S\", \"a=b\", \"V\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"S\", \";comment\", \"V\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"S\", \"#comment\", \"V\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"S\", \"K\", \"a\" & vbCrLf & \"b\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime("Dim P As New Profile\nP.File = "+p+"\nP.SetString(\"S\", \"K\", \"a\" & Chr(0) & \"b\")\n",pie::ErrorCode::InvalidArgument);
    expectRuntime(std::string("Dim P As New Profile\nP.File = ")+p+u8"\nP.SetString(\"S\", \"K\", \"😀\")\n",pie::ErrorCode::Encoding);
    expectRuntime(std::string("Dim P As New Profile\nP.File = ")+p+u8"\nP.GetOrCreateString(\"S\", \"K\", \"😀\")\n",pie::ErrorCode::Encoding);

    // Instance limit of 64 simultaneous live Profile instances.
    {
        std::string many;
        for(int i=0;i<64;++i)many+="Dim P"+std::to_string(i)+" As New Profile\n";
        pie::Runtime ok64(compile(many));
        ok64.cycle({});
        ++checks;
        many+="Dim P64 As New Profile\n";
        expectRuntime(many,pie::ErrorCode::ResourceLimit);
    }
}

void testCompileDiagnostics(){
    // Without #Library "Profile.spx", Profile must NOT exist in Core.
    for(const auto* missing:{"Dim P As New Profile\n","Profile.File = \"C:\\a.ini\"\n","Profile.Close()\n"}){
        bool rejected=false;try{pie::compile(missing,[](auto&,auto&){return false;});}catch(const pie::Error&){rejected=true;}
        check(rejected,missing);
    }
    expectCompile("Dim Profile As Long\n");
    expectCompile("Dim P As New Profile\nProfile = P\n");
    expectCompile("Dim P As New Profile\nP.Dirty = True\n");
    expectCompile("Dim P As New Profile\nP.Exists = False\n");
    expectCompile("Dim P As New Profile\nP.File = 123\n");
    expectCompile("Dim P As New Profile\nP.AutoSave = 1\n");
    expectCompile("Dim P As New Profile\nP.AutoSave = \"True\"\n");
    expectCompile("Dim P As New Profile\nDim x As Long = P.Desconhecida\n");
    expectCompile("Dim P As New Profile\nP.Desconhecido()\n");
    expectCompile("Dim P As New Profile\nDim s As String = P.GetString(\"S\")\n");
    expectCompile("Dim P As New Profile\nDim n As Long = P.GetLong(\"S\", \"K\", \"1\")\n");
    expectCompile("Dim P As New Profile\nP.SetBoolean(\"S\", \"K\", 1)\n");
    expectCompile("Dim P As New Profile\nP.SetString(\"S\", \"K\", 123)\n");
    expectCompile("Dim P As New Profile\nP.Sections()\n");
    expectCompile("Dim P As New Profile\nDim s As String = P.Sections()\n");
    expectCompile("Dim P As New Profile\nDim k() As String\nk = P.Keys()\n");
    expectCompile("Dim P As New Profile\nDim s As String = P.GetOrCreateString(\"S\", \"K\")\n");
}
}

int main(){
    try{
        Temp temp;
        testDefaultsAndBadHandle();
        testAutoSaveTypedAndCp1252(temp.path);
        testBatchAutoSaveReloadClose(temp.path);
        testCommentsSectionsKeysAndDeletes(temp.path);
        testInstancesRoutinesWatchAndWorkers(temp.path);
        testErrorsAtomicityAndLimits(temp.path);
        testCompileDiagnostics();
        std::cout<<"PASS: "<<checks<<" Profile checks (CP1252/CRLF, typed Get/GetOrCreate/Set, AutoSave/batch/Reload/Save/Close, Sections/Keys, DeleteKey/DeleteSection, Watch, workers, atomicity and diagnostics)\n";
        return 0;
    }catch(const std::exception& error){
        std::cerr<<"FAIL after "<<checks<<" checks: "<<error.what()<<'\n';
        return 1;
    }
}
