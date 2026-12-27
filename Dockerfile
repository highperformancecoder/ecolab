FROM highperformancecoder/builttravisciimage
COPY . /root
RUN cd /root && make AEGIS=1

