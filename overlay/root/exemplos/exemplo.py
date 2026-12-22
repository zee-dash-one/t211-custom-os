#!/usr/bin/env python3
"""Exemplo para testar o zver: aspas triplas
atravessando linhas."""
import os, sys

@staticmethod
def soma(a, b=0x1F):
    # comentario
    if a is None:
        return None
    return f"total: {a + b}" + 'fim'

class Caixa:
    nome = "teste"
    valor = 1_000 + 3.5e-2
