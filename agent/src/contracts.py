"""Provider-neutral agent and API tool contracts; no provider or system access."""
from abc import ABC, abstractmethod
from dataclasses import dataclass
from enum import Enum
from typing import Any, Mapping

class Permission(str, Enum): READ_ONLY="READ_ONLY"; SAFE_WRITE="SAFE_WRITE"; PRIVILEGED="PRIVILEGED"
@dataclass(frozen=True)
class ToolDefinition: name: str; permission: Permission; method: str; path: str; requires_approval: bool = False
class ApiClient(ABC):
    @abstractmethod
    def request(self, method: str, path: str, body: Mapping[str, Any] | None = None) -> Mapping[str, Any]: ...
class ModelProvider(ABC):
    @abstractmethod
    def complete(self, messages: list[Mapping[str, str]], tools: list[ToolDefinition]) -> Mapping[str, Any]: ...
class ApprovalGate(ABC):
    @abstractmethod
    def approve(self, tool: ToolDefinition, arguments: Mapping[str, Any]) -> bool: ...
