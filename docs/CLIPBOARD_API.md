# Clipboard — área de transferência do Windows

Use `Clipboard` diretamente no script. A API segue os nomes do VB6 para consultar formatos e ler/gravar texto. `SavePicture` recebe diretamente o caminho do arquivo no ScriptPIE.

| Membro | Contrato |
|---|---|
| `Clipboard.GetFormat(Formato As Long) As Boolean` | Indica se o formato está disponível. `vbCFText` também aceita texto Unicode. RTF e Link são consultados pelos nomes registrados no Windows, não pelo valor legado como ID Win32. |
| `Clipboard.SetText(Texto As String) As Boolean` | Substitui o conteúdo por texto Unicode. `""` grava texto vazio. NUL interno gera erro 5 antes de alterar o conteúdo. |
| `Clipboard.GetText() As String` | Devolve texto convertido para `Option String Code`. Sem texto, devolve `""`; use `GetFormat(vbCFText)` para distinguir de texto presente, mas vazio. |
| `Clipboard.SavePicture(Arquivo As String) As Boolean` | Exporta bitmap do clipboard para caminho absoluto `.bmp` ou `.png`, substituindo o arquivo se existir. Retorna `False` se não houver bitmap; nesse caso não escreve arquivo. Limites de 16 Mi pixels para a imagem e de 16 MiB para o arquivo exportado. |
| `Clipboard.Clear() As Boolean` | Remove todo o conteúdo da área de transferência. |

Clipboard ocupado e falhas do Windows geram erro recuperável `57`. A operação não repete tentativas de abrir o clipboard. O objeto só está disponível no runtime principal. A consulta de formato não importa o conteúdo: `GetFormat(vbCFRTF)`, por exemplo, só verifica disponibilidade de RTF.

## Constantes

| Constante | Valor | Formato |
|---|---:|---|
| `vbCFText` | `1` | Texto |
| `vbCFBitmap` | `2` | Bitmap |
| `vbCFMetafile` | `3` | Metafile Windows |
| `vbCFDIB` | `8` | Bitmap independente de dispositivo |
| `vbCFPalette` | `9` | Paleta |
| `vbCFEMetafile` | `14` | Metafile aprimorado |
| `vbCFFiles` | `15` | Lista de arquivos |
| `vbCFLink` | `-16640` (`&HBF00`) | Link DDE (`Link`) |
| `vbCFRTF` | `-16639` (`&HBF01`) | Rich Text Format |
| `vbCFUnicodeText` | `13` | Texto Unicode, extensão Win32 |
| `vbCFDIBV5` | `17` | DIB versão 5, extensão Win32 |

Os valores `0xBF00` e `0xBF01` também são aceitos para os dois formatos legados. Veja os [formatos padrão do Win32](https://learn.microsoft.com/windows/win32/dataxchg/standard-clipboard-formats).

```vb
If Clipboard.GetFormat(vbCFText) Then
    Dim Recebido As String = Clipboard.GetText()
    Debug.Print(Recebido)
End If
```

Exemplo: `examples/Clipboard.spie`. O teste `clipboard_windows` usa uma estação de janelas isolada da área de transferência do usuário e verifica texto Unicode/ANSI, RTF registrado, BMP/PNG e ausência de dados.
