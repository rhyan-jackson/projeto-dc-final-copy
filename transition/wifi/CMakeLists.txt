idf_component_register(
    SRCS "webpanel.c"
    INCLUDE_DIRS "include"
    EMBED_TXTFILES
        "certs/servercert.pem"
        "certs/prvtkey.pem"
)

#  Coloque os ficheiros PEM em components/webpanel/certs/
#  Você pode gerar um certificado self-signed com algo assim:
#
#  openssl req -newkey rsa:2048 -nodes -keyout prvtkey.pem \
#              -x509 -days 3650 -out servercert.pem \
#              -subj "/CN=esp32.local"
#
#  Depois, rode idf.py build para embutir esses ficheiros no firmware.
