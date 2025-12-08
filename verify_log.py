import hmac
import hashlib
import sys

# A mesma chave de 32 bytes que você gravou no eFuse (BLOCK_KEY5)
# Exemplo fictício: 000102...1F
KEY_HEX = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f"
KEY_BYTES = bytes.fromhex(KEY_HEX)


def verify_file(filepath):
    with open(filepath, "r") as f:
        lines = f.readlines()

    print(f"Verificando {len(lines) - 1} entradas...")

    for i, line in enumerate(lines):
        line = line.strip()
        if i == 0 or not line:
            continue  # Pula header e linhas vazias

        # Separa os dados da assinatura (última vírgula)
        try:
            parts = line.rsplit(",", 1)
            data_part = parts[0]
            signature_in_file = parts[1]

            # Recalcula o HMAC
            h = hmac.new(KEY_BYTES, data_part.encode("utf-8"), hashlib.sha256)
            calculated_sig = h.hexdigest()

            if calculated_sig != signature_in_file:
                print(f"[ALERTA] Linha {i + 1} INVÁLIDA/ADULTERADA!")
                print(f"   Dados: {data_part}")
                print(f"   Arquivo: {signature_in_file}")
                print(f"   Esperado: {calculated_sig}")
            # else:
            #    print(f"Linha {i+1} OK")

        except Exception as e:
            print(f"[ERRO] Linha {i + 1} mal formatada: {e}")


verify_file("sensor.log")
