# Teste conjunto da ER11 na branch ER8

Execute os comandos na raiz do repositório com Python 3.12, Linux x86-64 e GCC com C++17. Nenhum dado do jogo é necessário para conferir as duas séries de CPU.

```sh
D=turnip-v41/tests/er11
python3 -B "$D/verify.py"
python3 -B "$D/fila.py" --run /tmp/er11-nova-fila
g++ -O3 -std=c++17 -Wall -Wextra -Werror -pthread turnip-v41/validation/queue.cpp -o /tmp/er11-clock
for i in 1 2 3 4 5
do
  /tmp/er11-clock --paged > "/tmp/er11-nova-fila/paginated$i.csv"
done
python3 -B "$D/verify.py" --queue /tmp/er11-nova-fila
```

Escolha um diretório de saída novo. O teste completo alterna o controle e o candidato em 15 rodadas por tamanho e 256 entregas por rodada. Cinco execuções cobrem 192 mil entregas medidas. A verificação compara endereços, dados, contagens de travas e referências. O tempo relatado é a mediana das cinco medianas por execução. O controle representa uma alocação por registro. O candidato usa as páginas de CPU, o pool de endereços simulados e a liberação em lote do driver.

O segundo teste mantém as páginas nos dois lados e isola o relógio de descarte de históricos. Ele agrega 25 rodadas por tamanho com 2.048 entregas medidas em cada lado. A mediana do tempo da thread está incluída no tempo de ida e volta. Somar os dois duplicaria o trabalho. Um lote de um registro segue o caminho anterior e pode oscilar nos dois sentidos. A projeção de GPU não incorpora esses dois testes.

## Repetição privada

Use os comandos de [validação](../../validation/README.md) com o compilador atual, a referência reconstruída e o binário da execução 49 em `--previous`. Inclua também `--check-local`. Passe a pasta resultante para o verificador.

```sh
D=turnip-v41/tests/er11
python3 -B "$D/verify.py" --replay /tmp/replay
python3 -B "$D/shadows.py" /caminho/mesa ir3-static.tar.gz /caminho/cache.zip /tmp/sombras.csv
```

O verificador exige os sete grupos da projeção e os mesmos números de saídas, descartes e buffers. Compara a contagem de instruções, atrasos estimados, preâmbulo, registros, ocupação e acessos de spill com a execução 49. O controle ER8 continua separado. A contagem de atrasos pode aumentar em alguns pares contra a ER8 e aparece separadamente no relatório.

A sonda de sombras recompila uma cópia temporária do escalonador e compara a prioridade original com os limiares 14, 16 e 18. As três opções usam a mesma regra para três amostras. Os arquivos de entrada e os resultados por módulo ficam locais. Use apenas arquivos de origem confiável. O teste não avalia imagens nem mede tempos de execução na GPU.
