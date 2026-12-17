# Diagnóstico da ER12

A execução 60 usa o código de produção do commit 0d963f5085e92c5e8b8d1dac436c2ca6a071bc1e.
Os testes adicionais deste diretório rodam no Linux, fora do empacotamento.
Entradas privadas e resultados por shader devem ficar fora do Git.

## Concorrência e consumo de CPU

Execute na raiz do repositório.

```sh
set -eu
T=turnip-v41
D=$T/tests/er12
tmp=$(mktemp -d)
for test in contention queue12
do
    g++ -O3 -pthread -I"$T" -std=c++17 -Wall -Wextra -Werror "$D/$test.cpp" -o "$tmp/$test"
done
timeout 60 "$tmp/contention"
for i in 1 2 3
do
    "$tmp/queue12" --paged >"$tmp/er11-$i.csv"
    "$tmp/queue12" >"$tmp/base-$i.csv"
done
report="$PWD/$D/medians.py"
(cd "$tmp" && python3 -B "$report")
```

O primeiro teste bloqueia deliberadamente o alocador e tenta obter o mutex da
submissão durante a liberação das referências. Cada ciclo usa 128 registros.
O modelo de CPU alterna 10 rodadas de 2048 pedidos por tamanho, com 64 de
aquecimento. A opção --paged mantém o custo do histórico e das páginas da
ER11 nos dois lados, isolando a mudança de posição do descarte. Sem ela o
controle usa alocações individuais. Compare CPU e tempo total separadamente.

## Falhas na submissão

Forneça tu_queue.cc do Mesa da receita imediatamente antes e depois de
aplicar er12-submit.patch. O teste extrai os blocos reais de controle e
substitui os pontos de falha, as estruturas Vulkan e as chamadas do sistema.
O compilador precisa aceitar C++17 e UBSan.

```sh
python3 -B turnip-v41/tests/er12/failures.py "$ANTES" -DBASELINE
python3 -B turnip-v41/tests/er12/failures.py "$DEPOIS"
```

A referência imprime cinco saídas bloqueadas. A candidata exige a liberação
da fila e a propagação dos erros, incluindo falha de criação da submissão.

## P99 dos quadros

```sh
python3 -B turnip-v41/tests/er12/p99.py "$LOG_ER8" "$LOG_CANDIDATA"
```

O relatório usa Python 3, NumPy e SciPy com os logs completos no formato
do Daedalus 0.2.19. Exclui as cinco janelas iniciais e janelas de quadros
com compilação. Exige contagens consistentes e perfis de GPU sem descartes.
A comparação de quadros usa desenhos totais, quatro grupos de desenho e
escritas de descritores. O pareamento de custo mínimo usa a soma dos quadrados
das diferenças relativas à média do par, sem reutilizar janelas e com limite
de 10% em cada dimensão. A variante por modo usa a fração copied/eligible
como indicador do regime ER218. Acima de 90% é misto, zero é controle e o
restante é transição. Sem amostras por quadro, a média dos P99 das janelas
não permite reconstruir o P99 da sessão. Os índices 31 e 32 e o corte inicial
6 a 12 são recortes exploratórios do par original. A análise de GPU usa seu
próprio pareamento por contagem de segmentos de cinco grupos. Os intervalos
de GPU e CPU têm relógios diferentes. Nunca some os tempos de espera aos
intervalos observados.
