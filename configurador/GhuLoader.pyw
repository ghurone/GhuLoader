"""GhuLoader.pyw - abre o configurador do cartao sem janela de terminal (clique duplo)."""
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import configurador  # noqa: E402

configurador.Janela(configurador.ct.achar_cartao()).rodar()
