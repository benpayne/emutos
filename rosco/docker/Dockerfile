# Cross toolchain for EmuTOS and Atari .TOS/.PRG programs.
FROM ubuntu:24.04
RUN apt-get update \
 && apt-get install -y --no-install-recommends software-properties-common ca-certificates gpg gpg-agent \
 && add-apt-repository -y ppa:vriviere/ppa \
 && apt-get install -y --no-install-recommends \
      cross-mint-essential gcc libc6-dev make git bsdextrautils python3 \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
